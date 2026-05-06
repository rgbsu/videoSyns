#pragma once
#include <string>
#include <cstdint>

struct SDL_Renderer;
struct SDL_Texture;

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libswscale/swscale.h>
}

#include <SDL2/SDL.h>
#include <string>

struct VideoInfo {
    std::string codec_name;
    int width = 0;
    int height = 0;
    double fps = 0.0;
    int64_t duration_ms = 0;
    int bitrate = 0;
};

struct AudioParams {
    int sample_rate = 0;
    int channels = 0;
    int bytes_per_sample = 0;
};

enum DecodeResult {
    DECODE_NONE  = 0,
    DECODE_VIDEO = 1,
    DECODE_AUDIO = 2,
    DECODE_EOF   = -1
};

class MediaPlayer {
public:
    MediaPlayer();
    ~MediaPlayer();

    bool OpenFile(const char* path);
    void Close();
    bool IsOpen() const { return m_formatContext != nullptr; }
    const VideoInfo& GetVideoInfo() const { return m_videoInfo; }

    DecodeResult DecodeFrame();

    AVFrame* GetVideoFrame()  { return m_hasVideo ? m_frame : nullptr; }
    AVFrame* GetAudioFrame()  { return m_hasAudio ? m_audioFrame : nullptr; }
    void     ReleaseVideoFrame() { m_hasVideo = false; }
    void     ReleaseAudioFrame() { m_hasAudio = false; }

    AudioParams GetAudioParams() const;

    bool    Seek(double seconds);
    double  GetPositionSeconds() const;
    int64_t GetDurationMs()        const { return m_videoInfo.duration_ms; }

    std::string GetThumbnailCachePath() const;
    SDL_Texture* GenerateThumbnail(SDL_Renderer* renderer) const;

private:
    AVFormatContext* m_formatContext = nullptr;
    AVStream*        m_videoStream = nullptr;
    AVStream*        m_audioStream = nullptr;
    int              m_videoStreamIndex = -1;
    int              m_audioStreamIndex = -1;

    AVCodecContext*  m_videoCodecCtx = nullptr;
    AVCodecContext*  m_audioCodecCtx = nullptr;

    AVPacket* m_packet = nullptr;
    AVFrame*  m_frame = nullptr;
    AVFrame*  m_audioFrame = nullptr;

    bool m_hasVideo = false;
    bool m_hasAudio = false;

    int64_t   m_currentPts = AV_NOPTS_VALUE;
    VideoInfo m_videoInfo;

    bool OpenCodec(AVStream* stream, AVCodecContext** ctxOut);
    void FlushCodecs();
};
