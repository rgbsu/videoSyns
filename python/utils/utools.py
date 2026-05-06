# ===================== 偶数尺寸工具函数（解决x264编码器要求） =====================
def make_even(num):
    """确保数值为偶数（x264编码器要求宽/高必须是2的倍数）"""
    num = int(num)
    if num % 2 == 0:
        return num
    # 保证最小尺寸且为偶数
    return num + 1 if num > 2 else num - 1


# ===================== 边界保护工具函数（新增偶数校验） =====================
def validate_roi(roi, video_width, video_height):
    """
    边界保护：校验并修正ROI坐标，确保在视频范围内、尺寸合法且为偶数
    :param roi: 原始框选ROI (x, y, w, h)
    :param video_width: 原视频宽度
    :param video_height: 原视频高度
    :return: 修正后的合法ROI (x, y, w, h)
    """
    if not roi:
        return None
    x, y, w, h = roi

    # 1. 限制坐标在视频范围内
    x = max(0, min(x, video_width))
    y = max(0, min(y, video_height))
    w = max(20, min(w, video_width - x))  # 最小宽度20，避免过小裁剪
    h = max(20, min(h, video_height - y))  # 最小高度20

    # 2. 确保宽高为正、不超出视频且为偶数（核心修复：解决x264报错）
    w = make_even(w)
    h = make_even(h)
    x = make_even(x)  # x/y也建议为偶数，避免偏移导致尺寸异常
    y = make_even(y)

    # 3. 二次校验（避免偶数转换后超出边界）
    w = min(w, make_even(video_width - x - 1))
    h = min(h, make_even(video_height - y - 1))

    return (x, y, w, h) if w >= 20 and h >= 20 else None