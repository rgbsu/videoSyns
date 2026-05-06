import numpy as np
import librosa
import scipy.signal
import PIL.Image
from scipy.ndimage import median_filter
from sklearn.decomposition import PCA
from moviepy.editor import VideoFileClip, clips_array
from moviepy.video.fx.all import mirror_x
from moviepy.video.fx.crop import crop

from utils.utools import make_even, validate_roi
# === 修复Pillow 10+兼容性 ===
if not hasattr(PIL.Image, 'ANTIALIAS'):
    PIL.Image.ANTIALIAS = PIL.Image.LANCZOS

# ===================== 原有同步器类（保留核心逻辑，新增裁剪参数） =====================
class RobustSynchronizer:
    def __init__(self, ref_video_path, target_video_path):
        self.ref_path = ref_video_path  # 参考视频（带要匹配的音乐）
        self.target_path = target_video_path  # 目标视频（要匹配的对象）
        self.sr = 22050
        self.hop_length = 512
        self.confidence_threshold = 0.3

    def preprocess_audio(self, y, sr):
        """音频预处理：返回 (处理后音频, 开头裁剪的秒数)"""
        y = librosa.util.normalize(y)
        sos = scipy.signal.butter(5, 60, 'hp', fs=sr, output='sos')
        y_filtered = scipy.signal.sosfiltfilt(sos, y)

        energy = librosa.feature.rms(y=y_filtered, hop_length=self.hop_length)[0]
        non_silent_mask = energy > 0.01 * np.max(energy)
        non_silent_indices = librosa.frames_to_samples(
            np.where(non_silent_mask)[0], hop_length=self.hop_length
        )
        trim_start_sec = 0.0
        if len(non_silent_indices) > 0:
            trim_start_sec = non_silent_indices[0] / sr
            y_filtered = y_filtered[non_silent_indices[0]:non_silent_indices[-1]]

        block_size = 2 * sr
        num_blocks = len(y_filtered) // block_size + 1
        y_blocked = []
        for i in range(num_blocks):
            block = y_filtered[i * block_size:(i + 1) * block_size]
            if len(block) > 0:
                y_blocked.append(librosa.util.normalize(block))
        y_filtered = np.concatenate(y_blocked)
        return y_filtered, trim_start_sec

    def get_enhanced_features(self, y, sr, pca_model=None):
        """
        特征提取：chroma + onset + tempogram(PCA) + mfcc + rms
        pca_model: 外部传入的PCA模型，为None时拟合新模型，否则用已有模型transform
        返回: (chroma, onset, tempogram, mfcc, rms, pca_model)
        """
        # 1. 预处理：过滤高频
        sos = scipy.signal.butter(5, 8000, 'lp', fs=sr, output='sos')
        y = scipy.signal.sosfiltfilt(sos, y)

        # 2. 多维度特征提取
        chroma = librosa.feature.chroma_cens(
            y=y, sr=sr, hop_length=self.hop_length, fmin=50
        )
        onset = librosa.onset.onset_strength(
            y=y, sr=sr, hop_length=self.hop_length, aggregate=np.median
        )
        tempogram = librosa.feature.tempogram(
            y=y, sr=sr, hop_length=self.hop_length, win_length=32
        )
        mfcc = librosa.feature.mfcc(
            y=y, sr=sr, hop_length=self.hop_length, n_mfcc=13
        )
        rms = librosa.feature.rms(y=y, hop_length=self.hop_length)[0]

        # 3. Tempogram PCA降维：使用共享模型保证坐标空间一致
        if pca_model is None:
            pca_model = PCA(n_components=16)
            tempogram = pca_model.fit_transform(tempogram.T).T
        else:
            tempogram = pca_model.transform(tempogram.T).T

        # 4. 特征标准化
        chroma = librosa.util.normalize(chroma, axis=1)
        onset = librosa.util.normalize(onset)
        tempogram = librosa.util.normalize(tempogram, axis=1)
        mfcc = librosa.util.normalize(mfcc, axis=1)
        rms = librosa.util.normalize(rms)

        # 5. 时间平滑
        chroma = median_filter(chroma, size=(1, 3))
        onset = median_filter(onset, size=3)
        mfcc = median_filter(mfcc, size=(1, 3))
        tempogram = median_filter(tempogram, size=(1, 3))

        # 6. 帧对齐
        frame_lengths = [
            chroma.shape[1], len(onset), tempogram.shape[1], mfcc.shape[1],
            len(rms)
        ]
        min_frames = min(frame_lengths)
        chroma = chroma[:, :min_frames]
        onset = onset[:min_frames]
        tempogram = tempogram[:, :min_frames]
        mfcc = mfcc[:, :min_frames]
        rms = rms[:min_frames]

        return chroma, onset, tempogram, mfcc, rms, pca_model

    def multi_segment_matching(self, long_y, short_y, sr):
        """多段匹配：自适应分段 + 共享PCA + 多特征互相关 + 加权聚类"""
        short_duration = len(short_y) / sr

        # 自适应分段策略
        segments = []
        seg_starts_sec = []
        if short_duration < 5:
            segments = [short_y]
            seg_starts_sec = [0.0]
        else:
            n_segments = min(8, max(3, int(short_duration / 5)))
            segment_dur = max(short_duration / n_segments, 2.0)
            segment_samples = int(segment_dur * sr)
            step = segment_samples // 2  # 50%重叠

            for start in range(0, len(short_y) - segment_samples + 1, step):
                end = start + segment_samples
                segments.append(short_y[start:end])
                seg_starts_sec.append(start / sr)
                if len(segments) >= n_segments * 2:
                    break

        if len(segments) == 0:
            segments = [short_y]
            seg_starts_sec = [0.0]

        candidate_offsets = []
        candidate_confidences = []

        # 先对long音频提取特征并拟合PCA
        c_long, o_long, t_long, m_long, r_long, pca_model = self.get_enhanced_features(long_y, sr)

        for idx, seg in enumerate(segments):
            # 用同一个pca_model保证坐标空间一致
            c_short, o_short, t_short, m_short, r_short, _ = self.get_enhanced_features(
                seg, sr, pca_model=pca_model
            )

            if c_short.shape[1] >= c_long.shape[1]:
                continue

            corr_chroma = scipy.signal.correlate(c_long, c_short, mode='valid').sum(axis=0) * 0.35
            corr_onset = scipy.signal.correlate(o_long, o_short, mode='valid') * 0.10
            corr_tempogram = scipy.signal.correlate(t_long, t_short, mode='valid').sum(axis=0) * 0.25
            corr_mfcc = scipy.signal.correlate(m_long, m_short, mode='valid').sum(axis=0) * 0.15
            corr_rms = scipy.signal.correlate(r_long, r_short, mode='valid') * 0.15

            min_corr_len = min(len(corr_chroma), len(corr_onset), len(corr_tempogram),
                               len(corr_mfcc), len(corr_rms))
            total_corr = (
                    corr_chroma[:min_corr_len] + corr_onset[:min_corr_len] +
                    corr_tempogram[:min_corr_len] + corr_mfcc[:min_corr_len] +
                    corr_rms[:min_corr_len]
            )

            total_corr_smoothed = median_filter(total_corr, size=11)
            peaks, props = scipy.signal.find_peaks(
                total_corr_smoothed,
                height=np.max(total_corr_smoothed) * 0.5,
                distance=int(5 * sr / self.hop_length)
            )

            if len(peaks) == 0:
                continue

            peak_confidences = props['peak_heights'] / np.max(total_corr_smoothed)
            seg_start_sec = seg_starts_sec[idx]
            for peak, conf in zip(peaks, peak_confidences):
                if conf < self.confidence_threshold:
                    continue
                peak_sec = librosa.frames_to_time(peak, sr=sr, hop_length=self.hop_length)
                offset = peak_sec - seg_start_sec
                candidate_offsets.append(offset)
                candidate_confidences.append(conf)

        if len(candidate_offsets) == 0:
            raise ValueError("无有效匹配峰值，无法计算偏移量")

        # 偏移量聚类
        offset_clusters = {}
        cluster_threshold = 0.5
        for offset, conf in zip(candidate_offsets, candidate_confidences):
            cluster_key = None
            for key in offset_clusters.keys():
                if abs(offset - key) < cluster_threshold:
                    cluster_key = key
                    break
            if cluster_key is None:
                cluster_key = offset
            offset_clusters[cluster_key] = offset_clusters.get(cluster_key, 0) + conf

        # 选出最佳聚类，用加权均值精化偏移量
        best_cluster_key = max(offset_clusters.items(), key=lambda x: x[1])[0]
        cluster_offsets = []
        cluster_weights = []
        for offset, conf in zip(candidate_offsets, candidate_confidences):
            if abs(offset - best_cluster_key) < cluster_threshold:
                cluster_offsets.append(offset)
                cluster_weights.append(conf)

        best_offset = np.average(cluster_offsets, weights=cluster_weights)
        best_confidence = sum(cluster_weights) / sum(candidate_confidences) if sum(candidate_confidences) > 0 else 0
        return best_offset, best_confidence

    def find_best_offset_segment(self):
        """偏移量计算：自动交换ref/target + 补偿静音裁剪"""
        y_ref, sr_ref = librosa.load(self.ref_path, sr=None, mono=True, res_type='kaiser_best')
        y_target, sr_target = librosa.load(self.target_path, sr=None, mono=True, res_type='kaiser_best')

        self.sr = max(sr_ref, sr_target)
        y_ref = librosa.resample(y_ref, orig_sr=sr_ref, target_sr=self.sr)
        y_target = librosa.resample(y_target, orig_sr=sr_target, target_sr=self.sr)

        y_ref_processed, ref_trim = self.preprocess_audio(y_ref, self.sr)
        y_target_processed, target_trim = self.preprocess_audio(y_target, self.sr)

        # 自动选择短/长音频，确保short_y < long_y
        swapped = False
        if len(y_ref_processed) <= len(y_target_processed):
            short_y = y_ref_processed
            long_y = y_target_processed
        else:
            short_y = y_target_processed
            long_y = y_ref_processed
            swapped = True

        relative_offset, confidence = self.multi_segment_matching(long_y, short_y, self.sr)

        # 补偿静音裁剪偏移，并处理交换情况
        if swapped:
            final_offset = -(relative_offset + ref_trim - target_trim)
        else:
            final_offset = relative_offset + target_trim - ref_trim

        max_valid_offset = len(long_y) / self.sr - 5
        final_offset = np.clip(final_offset, -(len(short_y) / self.sr - 5), max_valid_offset)

        return final_offset, confidence

    def sync_and_save(self, output_path="robust_synced.mp4", is_mirror=True,
                      ref_crop_roi=None, target_crop_roi=None):
        """
        新增裁剪参数：
        - ref_crop_roi: 参考视频裁剪区域 (x, y, w, h)
        - target_crop_roi: 目标视频裁剪区域 (x, y, w, h)
        【修改】：增加边界校验，确保裁剪尺寸与原视频匹配
        """
        offset, confidence = self.find_best_offset_segment()

        # 【新增】资源释放保护：确保clip被正确关闭
        clip_ref = None
        clip_target = None
        final_clip = None
        try:
            clip_ref = VideoFileClip(self.ref_path)
            clip_target = VideoFileClip(self.target_path)

            # 【修改】1. 获取原视频真实尺寸，校验ROI边界
            ref_original_w, ref_original_h = clip_ref.w, clip_ref.h
            target_original_w, target_original_h = clip_target.w, clip_target.h

            # 边界保护：修正ROI
            ref_crop_roi = validate_roi(ref_crop_roi, ref_original_w, ref_original_h)
            target_crop_roi = validate_roi(target_crop_roi, target_original_w, target_original_h)

            # 2. 应用裁剪（如果有选择合法ROI）
            # # 统一分辨率：保持裁剪后原始比例，避免拉伸 + 修复奇偶问题
            # # 以参考视频高度为基准，等比例缩放目标视频
            if ref_crop_roi and target_crop_roi:
                x1, y1, w1, h1 = ref_crop_roi
                x2, y2, w2, h2 = target_crop_roi
                clip_ref = crop(clip_ref, x1=x1, y1=y1, width=w1, height=h1)
                clip_target = crop(clip_target, x1=x2, y1=y2, width=w2, height=h2)

                target_aspect = w2 / h2
                target_height = h1
                target_width = int(target_height * target_aspect)
                target_width = make_even(target_width)
                clip_target = clip_target.resize(
                    height=target_height,
                    width=target_width
                )

            # 3. 应用水平镜像
            if is_mirror:
                clip_target = clip_target.fx(mirror_x)

            # 4. 应用偏移量对齐
            if offset > 0:
                max_offset = min(abs(offset), clip_target.duration - 1)
                clip_target = clip_target.subclip(max_offset)
            else:
                max_offset = min(abs(offset), clip_ref.duration - 1)
                clip_ref = clip_ref.subclip(max_offset)

            # 5. 统一时长
            min_duration = min(clip_ref.duration, clip_target.duration) - 1
            clip_ref = clip_ref.subclip(0, min_duration).set_fps(clip_ref.fps)
            clip_target = clip_target.subclip(0, min_duration).set_fps(clip_target.fps)

            # 6. 合成并排视频
            final_clip = clips_array([[clip_ref, clip_target]])
            # 确保最终视频尺寸为偶数（关键修复）
            if final_clip.w % 2 != 0:
                # 宽度为奇数，调整到最近的偶数
                new_width = make_even(final_clip.w)
                final_clip = final_clip.resize(width=new_width)
            if final_clip.h % 2 != 0:
                # 高度为奇数，调整到最近的偶数
                new_height = make_even(final_clip.h)
                final_clip = final_clip.resize(height=new_height)

            if final_clip.h % 2 != 0 or final_clip.w % 2 != 0:
                print('Wrong output size\n',
                      f'target_resized:{clip_target.h, clip_target.w}\n',
                      f'clip_ref:{clip_ref.h, clip_ref.w}')
            final_clip = final_clip.set_audio(clip_target.audio).set_fps(clip_target.fps)

            # 7. 保存视频：增加参数确保尺寸一致
            final_clip.write_videofile(
                output_path,
                codec="libx264",
                audio_codec="aac",
                bitrate="5000k",
                threads=4,
                logger=None,
                preset="medium",  # 增加编码预设，避免尺寸异常
                ffmpeg_params=["-pix_fmt", "yuv420p"]  # 统一像素格式，兼容更多播放器
            )

            return offset, confidence
        finally:
            # 【新增】强制释放资源，避免内存泄漏/闪退
            if clip_ref:
                clip_ref.close()
            if clip_target:
                clip_target.close()
            if final_clip:
                final_clip.close()









