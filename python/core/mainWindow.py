from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout,
    QPushButton, QLabel, QFileDialog, QCheckBox, QProgressBar,
    QGroupBox, QGridLayout, QMessageBox, QSlider
)
from PyQt5.QtCore import Qt
from core.videoPlayer import VideoPreviewLabel
import sys
from core.videoProcessThread import VideoProcessThread
# ===================== 主窗口（测试用，可根据需求调整） =====================
class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("视频预览与框选同步工具")
        self.setGeometry(100, 100, 1200, 800)

        # 存储选中的ROI
        self.ref_roi = None
        self.target_roi = None

        # 中心窗口
        central_widget = QWidget()
        self.setCentralWidget(central_widget)
        main_layout = QVBoxLayout(central_widget)

        # 1. 视频选择区域
        select_layout = QHBoxLayout()
        self.ref_btn = QPushButton("选择参考视频")
        self.target_btn = QPushButton("选择目标视频")
        self.ref_btn.clicked.connect(lambda: self.load_video(self.ref_preview))
        self.target_btn.clicked.connect(lambda: self.load_video(self.target_preview))
        select_layout.addWidget(self.ref_btn)
        select_layout.addWidget(self.target_btn)
        main_layout.addLayout(select_layout)

        # 2. 预览区域
        preview_layout = QHBoxLayout()

        # 参考视频预览
        ref_group = QGroupBox("参考视频")
        ref_vlayout = QVBoxLayout(ref_group)
        self.ref_preview = VideoPreviewLabel()
        self.ref_preview.setMinimumSize(500, 400)
        self.ref_preview.roi_selected.connect(lambda roi: setattr(self, 'ref_roi', roi))
        # 参考视频控制
        ref_ctrl_layout = QHBoxLayout()
        self.ref_play_btn = QPushButton("播放/暂停")
        self.ref_stop_btn = QPushButton("停止")
        # 添加时间显示标签
        self.ref_time_label = QLabel("00:00 / 00:00")
        self.ref_progress = QSlider(Qt.Horizontal)
        self.ref_progress.setMinimum(0)
        self.ref_progress.setMaximum(100)
        self.ref_play_btn.clicked.connect(self.toggle_play)
        self.ref_stop_btn.clicked.connect(lambda: self.ref_preview.stop_play())
        # 连接进度条变化信号
        self.ref_progress.sliderPressed.connect(self.ref_slider_pressed)
        self.ref_progress.sliderReleased.connect(self.ref_slider_released)
        ref_ctrl_layout.addWidget(self.ref_play_btn)
        ref_ctrl_layout.addWidget(self.ref_stop_btn)
        ref_ctrl_layout.addWidget(self.ref_time_label)
        ref_ctrl_layout.addWidget(self.ref_progress)
        ref_vlayout.addWidget(self.ref_preview)
        ref_vlayout.addLayout(ref_ctrl_layout)

        # 目标视频预览
        target_group = QGroupBox("目标视频")
        target_vlayout = QVBoxLayout(target_group)
        self.target_preview = VideoPreviewLabel()
        self.target_preview.setMinimumSize(500, 400)
        self.target_preview.roi_selected.connect(lambda roi: setattr(self, 'target_roi', roi))
        # 目标视频控制
        target_ctrl_layout = QHBoxLayout()
        self.target_play_btn = QPushButton("播放/暂停")
        self.target_stop_btn = QPushButton("停止")
        # 添加时间显示标签
        self.target_time_label = QLabel("00:00 / 00:00")
        self.target_progress = QSlider(Qt.Horizontal)
        self.target_progress.setMinimum(0)
        self.target_progress.setMaximum(100)
        self.target_play_btn.clicked.connect(self.toggle_play)
        self.target_stop_btn.clicked.connect(lambda: self.target_preview.stop_play())
        # 连接进度条变化信号
        self.target_progress.sliderPressed.connect(self.target_slider_pressed)
        self.target_progress.sliderReleased.connect(self.target_slider_released)
        target_ctrl_layout.addWidget(self.target_play_btn)
        target_ctrl_layout.addWidget(self.target_stop_btn)
        target_ctrl_layout.addWidget(self.target_time_label)
        target_ctrl_layout.addWidget(self.target_progress)
        target_vlayout.addWidget(self.target_preview)
        target_vlayout.addLayout(target_ctrl_layout)

        preview_layout.addWidget(ref_group)
        preview_layout.addWidget(target_group)
        main_layout.addLayout(preview_layout)

        # 3. 处理控制区域
        process_layout = QHBoxLayout()
        self.mirror_check = QCheckBox("目标视频镜像")
        self.mirror_check.setChecked(True)
        self.process_btn = QPushButton("开始同步处理")
        self.process_btn.clicked.connect(self.start_process)
        self.progress_bar = QProgressBar()
        self.status_label = QLabel("就绪")
        process_layout.addWidget(self.mirror_check)
        process_layout.addWidget(self.process_btn)
        process_layout.addWidget(self.progress_bar)
        process_layout.addWidget(self.status_label)
        main_layout.addLayout(process_layout)

        # 连接播放进度条 - 从这里移除原来的seek_frame连接，改为连接到新函数
        # self.ref_progress.valueChanged.connect(lambda v: self.ref_preview.seek_frame(int(v)))
        # self.target_progress.valueChanged.connect(lambda v: self.target_preview.seek_frame(int(v)))

        # 连接时间更新信号
        self.ref_preview.time_updated.connect(self.on_ref_time_updated)
        self.target_preview.time_updated.connect(self.on_target_time_updated)

        # 连接滑轨值改变信号（实现实时拖动更新）
        self.ref_progress.valueChanged.connect(self.on_ref_progress_changed)
        self.target_progress.valueChanged.connect(self.on_target_progress_changed)

    def on_ref_progress_changed(self, value):
        """参考视频滑轨值改变时更新音频播放位置（仅在拖动时）"""
        if self.ref_preview.media_player.duration() > 0 and hasattr(self, '_ref_slider_being_dragged'):
            target_pos = int((value / self.ref_progress.maximum()) * self.ref_preview.media_player.duration())
            self.ref_preview.set_audio_position(target_pos)
            # 同时更新视频帧
            target_frame = int((value / self.ref_progress.maximum()) * self.ref_preview.total_frames)
            self.ref_preview.seek_frame(target_frame)

    def on_target_progress_changed(self, value):
        """目标视频滑轨值改变时更新音频播放位置（仅在拖动时）"""
        if self.target_preview.media_player.duration() > 0 and hasattr(self, '_target_slider_being_dragged'):
            target_pos = int((value / self.target_progress.maximum()) * self.target_preview.media_player.duration())
            self.target_preview.set_audio_position(target_pos)
            # 同时更新视频帧
            target_frame = int((value / self.target_progress.maximum()) * self.target_preview.total_frames)
            self.target_preview.seek_frame(target_frame)

    def on_ref_time_updated(self, position, duration):
        """参考视频时间更新槽函数"""
        if duration > 0:
            current_time_str = self.format_time(position)
            total_time_str = self.format_time(duration)
            self.ref_time_label.setText(f"{current_time_str} / {total_time_str}")

            # 更新滑轨位置，但避免在用户拖动时更新
            if not hasattr(self, '_ref_slider_being_dragged'):
                progress_value = int((position / duration) * self.ref_progress.maximum())
                self.ref_progress.setValue(progress_value)

    def on_target_time_updated(self, position, duration):
        """目标视频时间更新槽函数"""
        if duration > 0:
            current_time_str = self.format_time(position)
            total_time_str = self.format_time(duration)
            self.target_time_label.setText(f"{current_time_str} / {total_time_str}")

            # 更新滑轨位置，但避免在用户拖动时更新
            if not hasattr(self, '_target_slider_being_dragged'):
                progress_value = int((position / duration) * self.target_progress.maximum())
                self.target_progress.setValue(progress_value)

    def update_time_labels(self):
        """更新时间标签显示 - 现在主要通过信号槽更新"""
        # 此方法现在主要是为了向后兼容
        # 实际的时间更新通过time_updated信号完成
        pass

    def format_time(self, milliseconds):
        """格式化毫秒为MM:SS格式"""
        seconds = int(milliseconds / 1000)
        minutes = int(seconds / 60)
        seconds = seconds % 60
        return f"{minutes:02d}:{seconds:02d}"

    def ref_slider_pressed(self):
        """参考视频进度条按下时暂停播放，以便用户拖动"""
        if self.ref_preview.is_playing:
            self.ref_preview.pause_play()
            self.ref_play_btn.setText("播放")
        # 设置拖动标记
        self._ref_slider_being_dragged = True

    def ref_slider_released(self):
        """参考视频进度条释放时跳转到指定位置"""
        # 清除拖动标记
        if hasattr(self, '_ref_slider_being_dragged'):
            del self._ref_slider_being_dragged

        if self.ref_preview.total_frames > 0:
            slider_value = self.ref_progress.value()
            max_value = self.ref_progress.maximum()
            target_frame = int((slider_value / max_value) * self.ref_preview.total_frames)
            self.ref_preview.seek_frame(target_frame)

    def target_slider_pressed(self):
        """目标视频进度条按下时暂停播放，以便用户拖动"""
        if self.target_preview.is_playing:
            self.target_preview.pause_play()
            self.target_play_btn.setText("播放")
        # 设置拖动标记
        self._target_slider_being_dragged = True

    def target_slider_released(self):
        """目标视频进度条释放时跳转到指定位置"""
        # 清除拖动标记
        if hasattr(self, '_target_slider_being_dragged'):
            del self._target_slider_being_dragged

        if self.target_preview.total_frames > 0:
            slider_value = self.target_progress.value()
            max_value = self.target_progress.maximum()
            target_frame = int((slider_value / max_value) * self.target_preview.total_frames)
            self.target_preview.seek_frame(target_frame)

    def load_video(self, preview_label):
        path, _ = QFileDialog.getOpenFileName(
            self, "选择视频文件", "",
            "Video Files (*.mp4 *.avi *.mov *.mkv *.flv)"
        )
        if path:
            preview_label.load_video(path)
            # 更新进度条范围
            if preview_label.total_frames > 0:
                if preview_label == self.ref_preview:
                    self.ref_progress.setMaximum(preview_label.total_frames - 1)
                else:
                    self.target_progress.setMaximum(preview_label.total_frames - 1)

    def toggle_play(self):
        sender = self.sender()
        if sender == self.ref_play_btn:
            if self.ref_preview.is_playing:
                self.ref_preview.pause_play()
                sender.setText("播放")
            else:
                self.ref_preview.start_play()
                sender.setText("暂停")
        elif sender == self.target_play_btn:
            if self.target_preview.is_playing:
                self.target_preview.pause_play()
                sender.setText("播放")
            else:
                self.target_preview.start_play()
                sender.setText("暂停")

    def start_process(self):
        ref_path = self.ref_preview.video_path
        target_path = self.target_preview.video_path
        if not ref_path or not target_path:
            QMessageBox.warning(self, "警告", "请先选择参考视频和目标视频！")
            return

        # 选择输出路径
        output_path, _ = QFileDialog.getSaveFileName(
            self, "保存同步视频", "synced_video.mp4",
            "MP4 Files (*.mp4)"
        )
        if not output_path:
            return

        # 创建处理线程
        self.process_thread = VideoProcessThread(
            ref_path=ref_path,
            target_path=target_path,
            output_path=output_path,
            is_mirror=self.mirror_check.isChecked(),
            ref_roi=self.ref_roi,
            target_roi=self.target_roi
        )
        # 绑定信号
        self.process_thread.progress_signal.connect(self.progress_bar.setValue)
        self.process_thread.status_signal.connect(self.status_label.setText)
        self.process_thread.finish_signal.connect(self.on_process_finished)
        # 启动线程
        self.process_thread.start()
        self.process_btn.setEnabled(False)
        self.progress_bar.setValue(0)

    def on_process_finished(self, success, msg):
        self.process_btn.setEnabled(True)
        if success:
            QMessageBox.information(self, "成功", msg)
        else:
            QMessageBox.critical(self, "失败", msg)
        self.status_label.setText("就绪")



# ===================== 程序入口 =====================
if __name__ == "__main__":
    app = QApplication(sys.argv)
    window = MainWindow()
    window.show()
    sys.exit(app.exec_())