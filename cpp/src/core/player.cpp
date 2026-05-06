#include "player.h"
#include <direct.h>
#include <sys/stat.h>
#include <vector>

MediaPlayer::MediaPlayer() {
    m_packet     = av_packet_alloc();
    m_frame      = av_frame_alloc();
    m_audioFrame = av_frame_alloc();
}

MediaPlayer::~MediaPlayer() {
    Close();
    av_packet_free(&m_packet);
    av_frame_free(&m_frame);
    av_frame_free(&m_audioFrame);
}

bool MediaPlayer::OpenFile(const char* path) {
    Close();

    if (avformat_open_input(&m_formatContext, path, nullptr, nullptr) < 0)
        return false;
    if (avformat_find_stream_info(m_formatContext, nullptr) < 0) {
        Close();
        return false;
    }

    m_videoStreamIndex = av_find_best_stream(m_formatContext, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (m_videoStreamIndex >= 0) {
        m_videoStream = m_formatContext->streams[m_videoStreamIndex];
        if (!OpenCodec(m_videoStream, &m_videoCodecCtx)) {
            Close();
            return false;
        }
    }

    m_audioStreamIndex = av_find_best_stream(m_formatContext, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (m_audioStreamIndex >= 0) {
        m_audioStream = m_formatContext->streams[m_audioStreamIndex];
        if (!OpenCodec(m_audioStream, &m_audioCodecCtx)) {
            m_audioStreamIndex = -1;
            m_audioStream = nullptr;
        }
    }

    if (m_videoCodecCtx) {
        AVCodecParameters* par = m_videoStream->codecpar;
        m_videoInfo.codec_name = avcodec_get_name(m_videoCodecCtx->codec_id);
        m_videoInfo.width      = par->width;
        m_videoInfo.height     = par->height;
        m_videoInfo.bitrate    = par->bit_rate;

        AVRational fps = av_guess_frame_rate(m_formatContext, m_videoStream, nullptr);
        m_videoInfo.fps = fps.den ? av_q2d(fps) : 0.0;
    }

    if (m_formatContext->duration != AV_NOPTS_VALUE)
        m_videoInfo.duration_ms = m_formatContext->duration / 1000;

    return true;
}

void MediaPlayer::Close() {
    if (m_videoCodecCtx) { avcodec_free_context(&m_videoCodecCtx); m_videoCodecCtx = nullptr; }
    if (m_audioCodecCtx) { avcodec_free_context(&m_audioCodecCtx); m_audioCodecCtx = nullptr; }
    if (m_formatContext) { avformat_close_input(&m_formatContext); m_formatContext = nullptr; }
    m_videoStream = nullptr;
    m_audioStream = nullptr;
    m_videoStreamIndex = -1;
    m_audioStreamIndex = -1;
    m_hasVideo = false;
    m_hasAudio = false;
    m_currentPts = AV_NOPTS_VALUE;
    m_videoInfo = {};
}

bool MediaPlayer::OpenCodec(AVStream* stream, AVCodecContext** ctxOut) {
    AVCodecParameters* par = stream->codecpar;
    const AVCodec* codec = avcodec_find_decoder(par->codec_id);
    if (!codec) return false;

    AVCodecContext* ctx = avcodec_alloc_context3(codec);
    if (!ctx) return false;
    if (avcodec_parameters_to_context(ctx, par) < 0) { avcodec_free_context(&ctx); return false; }
    if (avcodec_open2(ctx, codec, nullptr) < 0)       { avcodec_free_context(&ctx); return false; }

    *ctxOut = ctx;
    return true;
}

AudioParams MediaPlayer::GetAudioParams() const {
    AudioParams ap;
    if (m_audioCodecCtx) {
        ap.sample_rate      = m_audioCodecCtx->sample_rate;
        ap.channels         = m_audioCodecCtx->ch_layout.nb_channels;
        ap.bytes_per_sample = av_get_bytes_per_sample(m_audioCodecCtx->sample_fmt);
        if (ap.bytes_per_sample < 1) ap.bytes_per_sample = 2;
        if (ap.channels < 1) ap.channels = 2;
        if (ap.sample_rate < 1) ap.sample_rate = 44100;
    }
    return ap;
}

DecodeResult MediaPlayer::DecodeFrame() {
    if (!m_formatContext) return DECODE_EOF;

    while (true) {
        if (av_read_frame(m_formatContext, m_packet) < 0)
            return DECODE_EOF;

        if (m_packet->stream_index == m_videoStreamIndex && m_videoCodecCtx) {
            if (avcodec_send_packet(m_videoCodecCtx, m_packet) < 0) {
                av_packet_unref(m_packet);
                continue;
            }
            av_packet_unref(m_packet);
            int ret = avcodec_receive_frame(m_videoCodecCtx, m_frame);
            if (ret == 0) {
                if (m_frame->pts != AV_NOPTS_VALUE)
                    m_currentPts = m_frame->pts;
                else if (m_frame->pkt_dts != AV_NOPTS_VALUE)
                    m_currentPts = m_frame->pkt_dts;
                m_hasVideo = true;
                return DECODE_VIDEO;
            }
            continue;
        }

        if (m_packet->stream_index == m_audioStreamIndex && m_audioCodecCtx) {
            if (avcodec_send_packet(m_audioCodecCtx, m_packet) < 0) {
                av_packet_unref(m_packet);
                continue;
            }
            av_packet_unref(m_packet);
            int ret = avcodec_receive_frame(m_audioCodecCtx, m_audioFrame);
            if (ret == 0) {
                m_hasAudio = true;
                return DECODE_AUDIO;
            }
            continue;
        }

        av_packet_unref(m_packet);
    }
}

void MediaPlayer::FlushCodecs() {
    if (m_videoCodecCtx) avcodec_flush_buffers(m_videoCodecCtx);
    if (m_audioCodecCtx) avcodec_flush_buffers(m_audioCodecCtx);
}

bool MediaPlayer::Seek(double seconds) {
    if (!m_formatContext) return false;

    int streamIdx = m_videoStreamIndex >= 0 ? m_videoStreamIndex : m_audioStreamIndex;
    if (streamIdx < 0) return false;

    AVStream* st = m_formatContext->streams[streamIdx];
    int64_t ts = av_rescale_q((int64_t)(seconds * AV_TIME_BASE),
                              AV_TIME_BASE_Q, st->time_base);
    int ret = av_seek_frame(m_formatContext, streamIdx, ts, AVSEEK_FLAG_BACKWARD);
    if (ret >= 0) FlushCodecs();
    m_hasVideo   = false;
    m_hasAudio   = false;
    m_currentPts = AV_NOPTS_VALUE;
    return ret >= 0;
}

double MediaPlayer::GetPositionSeconds() const {
    if (m_videoStream && m_currentPts != AV_NOPTS_VALUE)
        return m_currentPts * av_q2d(m_videoStream->time_base);
    return 0.0;
}

std::string MediaPlayer::GetThumbnailCachePath() const {
    if (!m_formatContext || !m_formatContext->url)
        return "";

    const char* url = m_formatContext->url;
    uint32_t hash = 0;
    while (*url) {
        hash = hash * 31 + (uint32_t)(unsigned char)*url;
        url++;
    }

    const char* home = getenv("USERPROFILE");
    if (!home) home = getenv("HOME");
    std::string base = home ? std::string(home) : ".";
    base += "/.VideoPlayer/thumbnails";

    struct stat st;
    if (stat(base.c_str(), &st) != 0) {
        _mkdir(base.c_str());
    }

    char buf[256];
    snprintf(buf, sizeof(buf), "%s/%08x.jpg", base.c_str(), hash);
    return std::string(buf);
}

SDL_Texture* MediaPlayer::GenerateThumbnail(SDL_Renderer* renderer) const {
    if (!m_formatContext || !renderer)
        return nullptr;

    AVFormatContext* tmpCtx = nullptr;
    if (avformat_open_input(&tmpCtx, m_formatContext->url, nullptr, nullptr) < 0)
        return nullptr;
    if (avformat_find_stream_info(tmpCtx, nullptr) < 0) {
        avformat_close_input(&tmpCtx);
        return nullptr;
    }

    int videoStreamIdx = av_find_best_stream(tmpCtx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (videoStreamIdx < 0) {
        avformat_close_input(&tmpCtx);
        return nullptr;
    }

    AVStream* videoStream = tmpCtx->streams[videoStreamIdx];
    const AVCodec* codec = avcodec_find_decoder(videoStream->codecpar->codec_id);
    if (!codec) {
        avformat_close_input(&tmpCtx);
        return nullptr;
    }

    AVCodecContext* codecCtx = avcodec_alloc_context3(codec);
    if (!codecCtx) {
        avformat_close_input(&tmpCtx);
        return nullptr;
    }
    avcodec_parameters_to_context(codecCtx, videoStream->codecpar);
    avcodec_open2(codecCtx, codec, nullptr);

    av_seek_frame(tmpCtx, videoStreamIdx, 0, AVSEEK_FLAG_BACKWARD);
    avcodec_flush_buffers(codecCtx);

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    bool found = false;

    while (av_read_frame(tmpCtx, pkt) >= 0) {
        if (pkt->stream_index == videoStreamIdx) {
            if (avcodec_send_packet(codecCtx, pkt) >= 0) {
                if (avcodec_receive_frame(codecCtx, frame) >= 0) {
                    found = true;
                    av_packet_unref(pkt);
                    break;
                }
            }
        }
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);

    if (!found) {
        av_frame_free(&frame);
        avcodec_free_context(&codecCtx);
        avformat_close_input(&tmpCtx);
        return nullptr;
    }

    int w = frame->width;
    int h = frame->height;
    SwsContext* sws = sws_getContext(w, h, (AVPixelFormat)frame->format,
                                      w, h, AV_PIX_FMT_BGRA,
                                      SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!sws) {
        av_frame_free(&frame);
        avcodec_free_context(&codecCtx);
        avformat_close_input(&tmpCtx);
        return nullptr;
    }

    std::vector<uint8_t> rgbBuf(w * h * 4);
    uint8_t* dstData[4] = { rgbBuf.data(), nullptr, nullptr, nullptr };
    int dstLinesize[4] = { w * 4, 0, 0, 0 };
    sws_scale(sws, frame->data, frame->linesize, 0, h, dstData, dstLinesize);
    sws_freeContext(sws);

    SDL_Texture* tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                          SDL_TEXTUREACCESS_STREAMING, w, h);
    if (tex) {
        void* pixels = nullptr;
        int pitch = 0;
        SDL_LockTexture(tex, nullptr, &pixels, &pitch);
        memcpy(pixels, rgbBuf.data(), w * h * 4);
        SDL_UnlockTexture(tex);
    }

    av_frame_free(&frame);
    avcodec_free_context(&codecCtx);
    avformat_close_input(&tmpCtx);
    return tex;
}
