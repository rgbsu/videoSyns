from PyQt5.QtCore import QThread, pyqtSignal
from core.videoSyns import RobustSynchronizer

# ===================== 视频处理线程（避免UI卡死） =====================
class VideoProcessThread(QThread):
    progress_signal = pyqtSignal(int)  # 进度信号
    status_signal = pyqtSignal(str)  # 状态信号
    finish_signal = pyqtSignal(bool, str)  # 完成信号 (是否成功, 消息)

    def __init__(self, ref_path, target_path, output_path, is_mirror, ref_roi, target_roi, confidence_thresh=0.25):
        super().__init__()
        self.ref_path = ref_path
        self.target_path = target_path
        self.output_path = output_path
        self.is_mirror = is_mirror
        self.ref_roi = ref_roi
        self.target_roi = target_roi
        self.confidence_thresh = confidence_thresh

    def run(self):
        try:
            self.status_signal.emit("初始化同步器...")
            syncer = RobustSynchronizer(self.ref_path, self.target_path)
            syncer.confidence_threshold = self.confidence_thresh

            self.status_signal.emit("提取音频特征并计算偏移量...")
            self.progress_signal.emit(30)

            self.status_signal.emit("裁剪视频区域并应用镜像...")
            self.progress_signal.emit(60)

            self.status_signal.emit("合成并保存对齐视频...")
            offset, confidence = syncer.sync_and_save(
                output_path=self.output_path,
                is_mirror=self.is_mirror,
                ref_crop_roi=self.ref_roi,
                target_crop_roi=self.target_roi
            )

            self.progress_signal.emit(100)
            self.finish_signal.emit(True, f"对齐完成！偏移量：{offset:.2f}秒，置信度：{confidence:.2f}")
        except Exception as e:
            self.finish_signal.emit(False, f"处理失败：{str(e)}")
            import traceback
            traceback.print_exc()
