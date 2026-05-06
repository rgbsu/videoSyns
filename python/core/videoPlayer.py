from PyQt5.QtCore import Qt, pyqtSignal, QTimer, QRect, QPoint, QUrl
from PyQt5.QtMultimedia import QMediaPlayer, QMediaContent
from PyQt5.QtWidgets import QLabel
import cv2
from PyQt5.QtGui import QImage, QPixmap, QPainter, QPen, QColor, QCursor
from utils.utools import make_even, validate_roi


# ===================== 视频预览与可调整框选控件（完整实现） =====================
class VideoPreviewLabel(QLabel):
    # 定义信号：发送选中的ROI（原视频真实坐标），可以是tuple或None
    roi_selected = pyqtSignal(object)  # 改为object以接受tuple或None
    # 播放状态信号
    play_status_changed = pyqtSignal(bool)
    # 时间更新信号
    time_updated = pyqtSignal(int, int)  # 发射当前位置和总时长（毫秒）

    # 缩放控制点枚举（仅保留四个角）
    NONE = 0
    TOP_LEFT = 1
    TOP_RIGHT = 2
    BOTTOM_LEFT = 3
    BOTTOM_RIGHT = 4

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setMouseTracking(True)
        self.setStyleSheet("background-color: #222222;")
        self.setAlignment(Qt.AlignCenter)

        # 视频播放相关
        self.video_path = None
        self.cap = None  # cv2视频捕获对象
        self.timer = QTimer(self)  # 播放定时器
        self.timer.setInterval(33)  # 约30fps
        self.timer.timeout.connect(self.update_frame)
        self.is_playing = False
        self.current_frame_idx = 0
        self.total_frames = 0
        self.fps = 30
        self.frame = None  # 当前显示的帧（缩放后）

        # 音频播放相关（新增）
        self.media_player = QMediaPlayer()
        # 设置播放器为静音，因为我们会在主窗口控制音量
        self.media_player.setMuted(False)

        # 连接播放进度信号
        self.media_player.positionChanged.connect(self._on_position_changed)
        self.media_player.durationChanged.connect(self._on_duration_changed)

        # 原视频尺寸和预览缩放比例
        self.original_size = (0, 0)  # (w, h)
        self.scale = 1.0  # 预览缩放比例
        self.offset = (0, 0)  # 预览帧在标签内的偏移（居中显示）

        # 框选相关
        self.is_dragging = False  # 是否拖拽整个框选区域
        self.is_resizing = False  # 是否缩放框选区域
        self.is_drawing = False  # 是否正在绘制新框
        self.resize_handle = self.NONE  # 当前缩放的控制点
        self.start_pos = QPoint(0, 0)  # 鼠标起始位置
        self.select_rect = QRect(0, 0, 0, 0)  # 预览界面的框选矩形
        self.roi = None  # 最终的原视频ROI (x,y,w,h)

    def __del__(self):
        """析构：释放资源"""
        self.stop_play()
        # 停止媒体播放器
        if hasattr(self, 'media_player') and self.media_player:
            try:
                self.media_player.stop()
                self.media_player.setMedia(QMediaContent())  # 清空媒体资源
            except:
                pass
        # 停止计时器
        if hasattr(self, 'timer') and self.timer:
            try:
                self.timer.stop()
            except:
                pass
        # 释放视频捕获对象
        if hasattr(self, 'cap') and self.cap:
            try:
                self.cap.release()
            except:
                pass

    # ========== 音频播放控制 ==========
    def load_audio(self, video_path):
        """加载视频的音频轨道"""
        # 停止当前音频播放
        if hasattr(self, 'media_player') and self.media_player:
            self.media_player.stop()
        # 加载新视频的音频
        media_content = QMediaContent(QUrl.fromLocalFile(video_path))
        self.media_player.setMedia(media_content)

    def play_audio(self):
        """播放音频"""
        self.media_player.play()

    def pause_audio(self):
        """暂停音频"""
        self.media_player.pause()

    def stop_audio(self):
        """停止音频"""
        self.media_player.stop()

    def set_audio_position(self, position_ms):
        """设置音频播放位置（毫秒）"""
        self.media_player.setPosition(position_ms)

    def _on_position_changed(self, position):
        """音频播放位置改变的回调函数 - 优化版，只处理同步逻辑"""
        # 发送时间更新信号给主窗口
        duration = self.media_player.duration()
        self.time_updated.emit(position, duration)

        # 同步视频帧到音频位置（只在播放时同步）
        if self.is_playing and self.cap and self.cap.isOpened() and duration > 0:
            frame_ratio = position / duration
            target_frame = int(frame_ratio * self.total_frames)

            # 避免频繁seek操作，只有在差异较大时才跳转
            if abs(target_frame - self.current_frame_idx) > 5:
                self.current_frame_idx = target_frame
                self.cap.set(cv2.CAP_PROP_POS_FRAMES, self.current_frame_idx)

                ret, frame = self.cap.read()
                if ret:
                    self._process_frame(frame)
                    self.update()

    def _on_duration_changed(self, duration):
        """音频时长改变的回调函数"""
        pass  # 可以在这里更新UI显示总时长

    # ========== 视频播放控制 ==========
    def load_video(self, video_path):
        """加载视频并初始化预览"""
        # 停止当前播放
        self.stop_play()
        # 释放旧的捕获对象
        if self.cap:
            self.cap.release()

        self.video_path = video_path
        self.cap = cv2.VideoCapture(video_path)
        if not self.cap.isOpened():
            self.setText("无法加载视频")
            self.original_size = (0, 0)
            self.frame = None
            self.roi = None
            self.select_rect = QRect(0, 0, 0, 0)
            return

        # 获取视频信息
        self.total_frames = int(self.cap.get(cv2.CAP_PROP_FRAME_COUNT))
        self.fps = self.cap.get(cv2.CAP_PROP_FPS) or 30

        # 设置定时器间隔以匹配视频FPS
        interval = int(1000 / self.fps) if self.fps > 0 else 33
        self.timer.setInterval(interval)

        self.original_size = (
            int(self.cap.get(cv2.CAP_PROP_FRAME_WIDTH)),
            int(self.cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
        )

        # 加载音频
        self.load_audio(video_path)

        # 读取第一帧并初始化预览
        self.current_frame_idx = 0
        ret, frame = self.cap.read()
        if ret:
            self._process_frame(frame)
        else:
            self.setText("无法读取视频帧")
            self.frame = None

        # 重置框选
        self.roi = None
        self.select_rect = QRect(0, 0, 0, 0)
        self.update()

    def start_play(self):
        """开始播放视频和音频"""
        if not self.cap or not self.cap.isOpened() or self.is_playing:
            return
        self.is_playing = True
        self.timer.start()
        # 同步播放音频
        self.play_audio()
        self.play_status_changed.emit(True)

    def pause_play(self):
        """暂停播放视频和音频"""
        self.is_playing = False
        self.timer.stop()
        # 暂停音频
        self.pause_audio()
        self.play_status_changed.emit(False)

    def stop_play(self):
        """停止播放并回到第一帧"""
        self.is_playing = False
        # 停止定时器
        if self.timer.isActive():
            self.timer.stop()
        # 停止音频
        self.stop_audio()
        if self.cap and self.cap.isOpened():
            self.cap.set(cv2.CAP_PROP_POS_FRAMES, 0)
            self.current_frame_idx = 0
            ret, frame = self.cap.read()
            if ret:
                self._process_frame(frame)
        self.play_status_changed.emit(False)
        self.update()

    def seek_frame(self, frame_idx):
        """跳转到指定帧"""
        if not self.cap or not self.cap.isOpened():
            return
        frame_idx = max(0, min(frame_idx, self.total_frames - 1))
        self.cap.set(cv2.CAP_PROP_POS_FRAMES, frame_idx)
        self.current_frame_idx = frame_idx

        # 读取目标帧
        ret, frame = self.cap.read()
        if ret:
            self._process_frame(frame)
            self.update()  # 重绘框选

    def _process_frame(self, frame):
        """处理帧：缩放、转换格式、计算偏移（居中显示）- 优化版本"""
        # 避免重复计算，只在尺寸变化时重新计算
        current_width = self.width()
        current_height = self.height()

        if current_width == 0 or current_height == 0:
            return

        # 缩放帧以适应标签大小（保持比例）
        h, w, ch = frame.shape
        self.scale = min(current_width / w, current_height / h)
        new_w = int(w * self.scale)
        new_h = int(h * self.scale)

        # 使用更快的插值方法
        self.frame = cv2.resize(frame, (new_w, new_h), interpolation=cv2.INTER_LINEAR)

        # 计算居中偏移
        offset_x = (current_width - new_w) // 2
        offset_y = (current_height - new_h) // 2
        self.offset = (offset_x, offset_y)

        # 转换为Qt图像 - 优化数据访问
        rgb_frame = cv2.cvtColor(self.frame, cv2.COLOR_BGR2RGB)
        qt_image = QImage(
            rgb_frame.data, new_w, new_h,
            rgb_frame.strides[0], QImage.Format_RGB888
        )
        # 设置pixmap而不立即刷新，让Qt自行管理刷新率
        self.setPixmap(QPixmap.fromImage(qt_image))

    def update_frame(self):
        """定时器回调：更新播放帧 - 专注于连续播放"""
        if not self.cap or not self.cap.isOpened() or not self.is_playing:
            return

        # 顺序读取下一帧
        ret, frame = self.cap.read()
        self.current_frame_idx += 1

        if ret:
            self._process_frame(frame)
            self.update()  # 重绘框选
        else:
            # 到达视频末尾，循环播放
            self.current_frame_idx = 0
            self.cap.set(cv2.CAP_PROP_POS_FRAMES, 0)
            ret, frame = self.cap.read()
            if ret:
                self._process_frame(frame)
                self.update()

    # ========== 坐标转换 ==========
    def preview_to_original(self, point):
        """将预览界面的坐标转换为原视频的真实坐标"""
        if self.scale == 0 or not self.original_size:
            return QPoint(0, 0)
        # 减去预览帧的偏移，再转换为原尺寸
        x = (point.x() - self.offset[0]) / self.scale
        y = (point.y() - self.offset[1]) / self.scale
        return QPoint(int(x), int(y))

    def original_to_preview(self, point):
        """将原视频坐标转换为预览界面坐标"""
        if self.scale == 0 or not self.original_size:
            return QPoint(0, 0)
        x = point.x() * self.scale + self.offset[0]
        y = point.y() * self.scale + self.offset[1]
        return QPoint(int(x), int(y))

    # ========== 框选与缩放逻辑 ==========
    def _get_resize_handle(self, pos):
        """判断鼠标所在的缩放控制点（仅四个角）"""
        if not self.select_rect.isValid() or self.is_drawing:
            return self.NONE

        # 控制点大小
        handle_size = 10
        rect = self.select_rect

        # 仅检查四个角
        if QRect(rect.left() - handle_size // 2, rect.top() - handle_size // 2, handle_size, handle_size).contains(pos):
            return self.TOP_LEFT
        if QRect(rect.right() - handle_size // 2, rect.top() - handle_size // 2, handle_size, handle_size).contains(
                pos):
            return self.TOP_RIGHT
        if QRect(rect.left() - handle_size // 2, rect.bottom() - handle_size // 2, handle_size, handle_size).contains(
                pos):
            return self.BOTTOM_LEFT
        if QRect(rect.right() - handle_size // 2, rect.bottom() - handle_size // 2, handle_size, handle_size).contains(
                pos):
            return self.BOTTOM_RIGHT

        return self.NONE

    def _adjust_rect(self, rect, handle, delta):
        """根据缩放控制点调整矩形（仅四个角）"""
        new_rect = QRect(rect)
        min_size = 20  # 最小框选尺寸（预览界面）
        max_x = self.offset[0] + self.frame.shape[1]
        max_y = self.offset[1] + self.frame.shape[0]

        if handle == self.TOP_LEFT:
            new_rect.setLeft(max(rect.left() + delta.x(), self.offset[0]))
            new_rect.setTop(max(rect.top() + delta.y(), self.offset[1]))
            # 限制最小尺寸
            if new_rect.width() < min_size:
                new_rect.setLeft(rect.right() - min_size)
            if new_rect.height() < min_size:
                new_rect.setTop(rect.bottom() - min_size)
        elif handle == self.TOP_RIGHT:
            new_rect.setRight(min(rect.right() + delta.x(), max_x))
            new_rect.setTop(max(rect.top() + delta.y(), self.offset[1]))
            if new_rect.width() < min_size:
                new_rect.setRight(rect.left() + min_size)
            if new_rect.height() < min_size:
                new_rect.setTop(rect.bottom() - min_size)
        elif handle == self.BOTTOM_LEFT:
            new_rect.setLeft(max(rect.left() + delta.x(), self.offset[0]))
            new_rect.setBottom(min(rect.bottom() + delta.y(), max_y))
            if new_rect.width() < min_size:
                new_rect.setLeft(rect.right() - min_size)
            if new_rect.height() < min_size:
                new_rect.setBottom(rect.top() + min_size)
        elif handle == self.BOTTOM_RIGHT:
            new_rect.setRight(min(rect.right() + delta.x(), max_x))
            new_rect.setBottom(min(rect.bottom() + delta.y(), max_y))
            if new_rect.width() < min_size:
                new_rect.setRight(rect.left() + min_size)
            if new_rect.height() < min_size:
                new_rect.setBottom(rect.top() + min_size)

        return new_rect

    # ========== 鼠标事件 ==========
    def mousePressEvent(self, event):
        if event.button() != Qt.LeftButton or self.frame is None:
            return

        pos = event.pos()
        # 重置所有状态
        self.is_dragging = False
        self.is_resizing = False
        self.is_drawing = False

        # 检查是否点击了缩放控制点
        self.resize_handle = self._get_resize_handle(pos)
        if self.resize_handle != self.NONE:
            # 开始缩放
            self.is_resizing = True
            self.start_pos = pos
        elif self.select_rect.contains(pos):
            # 开始拖拽整个框选区域
            self.is_dragging = True
            self.start_pos = pos
        else:
            # 开始绘制新框
            self.is_drawing = True
            # 限制起始点在预览帧范围内
            start_x = max(pos.x(), self.offset[0])
            start_y = max(pos.y(), self.offset[1])
            self.select_rect = QRect(start_x, start_y, 0, 0)
            self.start_pos = pos

        self.update()

    def mouseMoveEvent(self, event):
        if self.frame is None:
            return

        pos = event.pos()
        # 更新鼠标光标（仅在非绘制状态下检测控制点）
        if not self.is_drawing:
            handle = self._get_resize_handle(pos)
            cursor_map = {
                self.NONE: Qt.ArrowCursor,
                self.TOP_LEFT: Qt.SizeFDiagCursor,
                self.TOP_RIGHT: Qt.SizeBDiagCursor,
                self.BOTTOM_LEFT: Qt.SizeBDiagCursor,
                self.BOTTOM_RIGHT: Qt.SizeFDiagCursor
            }
            self.setCursor(QCursor(cursor_map[handle]))
        else:
            self.setCursor(Qt.ArrowCursor)

        # 仅在左键按下时处理交互
        if not event.buttons() & Qt.LeftButton:
            return

        if self.is_resizing:
            # 缩放框选区域
            delta = pos - self.start_pos
            self.select_rect = self._adjust_rect(self.select_rect, self.resize_handle, delta)
            self.start_pos = pos
            self.update()
        elif self.is_dragging:
            # 拖拽整个框选区域
            delta = pos - self.start_pos
            new_rect = QRect(self.select_rect)
            new_rect.translate(delta)
            # 限制在预览帧范围内
            new_rect.setLeft(max(new_rect.left(), self.offset[0]))
            new_rect.setTop(max(new_rect.top(), self.offset[1]))
            new_rect.setRight(min(new_rect.right(), self.offset[0] + self.frame.shape[1]))
            new_rect.setBottom(min(new_rect.bottom(), self.offset[1] + self.frame.shape[0]))
            self.select_rect = new_rect
            self.start_pos = pos
            self.update()
        elif self.is_drawing:
            # 绘制新的框选区域（仅在左键拖动时）
            end_x = min(pos.x(), self.offset[0] + self.frame.shape[1])
            end_y = min(pos.y(), self.offset[1] + self.frame.shape[0])
            self.select_rect = QRect(self.select_rect.topLeft(), QPoint(end_x, end_y))
            self.update()

    def mouseReleaseEvent(self, event):
        if event.button() != Qt.LeftButton or self.frame is None:
            return

        # 重置交互状态
        self.is_dragging = False
        self.is_resizing = False
        self.is_drawing = False
        self.resize_handle = self.NONE

        # 修正框选矩形（确保宽高为正）
        rect = self.select_rect.normalized()
        # 过滤过小的框选
        if rect.width() < 20 or rect.height() < 20:
            self.select_rect = QRect(0, 0, 0, 0)
            self.roi = None
            self.roi_selected.emit(None)
            self.update()
            return

        # 转换为原视频的真实坐标
        tl_original = self.preview_to_original(rect.topLeft())
        br_original = self.preview_to_original(rect.bottomRight())
        x = tl_original.x()
        y = tl_original.y()
        w = br_original.x() - tl_original.x()
        h = br_original.y() - tl_original.y()

        # 校验并修正ROI
        self.roi = validate_roi((x, y, w, h), self.original_size[0], self.original_size[1])
        # 发送ROI信号
        self.roi_selected.emit(self.roi)
        # 更新预览框选矩形（匹配修正后的ROI）
        if self.roi:
            x, y, w, h = self.roi
            new_tl = self.original_to_preview(QPoint(x, y))
            new_br = self.original_to_preview(QPoint(x + w, y + h))
            self.select_rect = QRect(new_tl, new_br)

        self.update()

    # ========== 重绘事件 ==========
    def paintEvent(self, event):
        super().paintEvent(event)
        if self.frame is None:
            return  # 只有在有帧时才检查是否需要绘制选择框

        # 只在暂停或静止状态绘制框选，避免在播放时频繁重绘
        if self.is_playing and self.select_rect.isValid():
            # 在播放期间仅绘制一个简化的边框
            painter = QPainter(self)
            pen = QPen(QColor(255, 68, 0), 2, Qt.SolidLine)
            painter.setPen(pen)
            painter.drawRect(self.select_rect)
            painter.end()
            return

        # 在暂停或交互状态下绘制完整的选择框
        if not self.select_rect.isValid():
            return

        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)

        # 绘制框选矩形
        pen = QPen(QColor(255, 68, 0), 2, Qt.SolidLine)
        painter.setPen(pen)
        painter.setBrush(QColor(255, 68, 0, 20))  # 半透明填充
        painter.drawRect(self.select_rect)

        # 绘制缩放控制点（仅四个角）
        handle_size = 10
        rect = self.select_rect
        pen.setWidth(1)
        painter.setPen(pen)
        painter.setBrush(QColor(255, 68, 0))

        # 四个角控制点
        painter.drawEllipse(rect.left() - handle_size // 2, rect.top() - handle_size // 2, handle_size, handle_size)
        painter.drawEllipse(rect.right() - handle_size // 2, rect.top() - handle_size // 2, handle_size, handle_size)
        painter.drawEllipse(rect.left() - handle_size // 2, rect.bottom() - handle_size // 2, handle_size, handle_size)
        painter.drawEllipse(rect.right() - handle_size // 2, rect.bottom() - handle_size // 2, handle_size, handle_size)

        painter.end()

    # ========== 尺寸变化事件 ==========
    def resizeEvent(self, event):
        """标签尺寸变化时重新缩放预览帧"""
        if self.video_path and self.cap and self.cap.isOpened():
            # 重新读取当前帧并缩放
            self.cap.set(cv2.CAP_PROP_POS_FRAMES, self.current_frame_idx)
            ret, frame = self.cap.read()
            if ret:
                self._process_frame(frame)
                # 更新框选矩形的位置（居中适配）
                if self.select_rect.isValid() and self.roi:
                    # 重新计算框选矩形（基于新的缩放比例）
                    x, y, w, h = self.roi
                    tl = self.original_to_preview(QPoint(x, y))
                    br = self.original_to_preview(QPoint(x + w, y + h))
                    self.select_rect = QRect(tl, br)
            self.update()

