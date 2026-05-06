#include "video_renderer.h"
#include <cstring>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

#include <SDL2/SDL.h>

void VideoRenderer::UpdateFrame(AVFrame* frame, SDL_Renderer* renderer) {
    int w = frame->width;
    int h = frame->height;
    AVPixelFormat fmt = (AVPixelFormat)frame->format;

    if (!m_swsCtx || w != m_texW || h != m_texH) {
        if (m_swsCtx) sws_freeContext(m_swsCtx);
        m_swsCtx = sws_getContext(w, h, fmt, w, h, AV_PIX_FMT_BGRA,
                                   SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!m_swsCtx) return;
    }

    if (!m_texture || w != m_texW || h != m_texH) {
        if (m_texture) SDL_DestroyTexture(m_texture);
        m_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                       SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!m_texture) return;
    }

    m_texW = w;
    m_texH = h;

    int rgbSize = w * h * 4;
    m_rgbBuffer.resize(rgbSize);

    uint8_t* dstData[4] = { m_rgbBuffer.data(), nullptr, nullptr, nullptr };
    int dstLinesize[4]  = { w * 4, 0, 0, 0 };
    sws_scale(m_swsCtx, frame->data, frame->linesize, 0, h, dstData, dstLinesize);

    void* texPixels = nullptr;
    int texPitch = 0;
    SDL_LockTexture(m_texture, nullptr, &texPixels, &texPitch);
    uint8_t* dst = (uint8_t*)texPixels;
    uint8_t* src = m_rgbBuffer.data();
    int rowBytes = w * 4;
    if (texPitch == rowBytes) {
        memcpy(dst, src, rgbSize);
    } else {
        for (int y = 0; y < h; y++) {
            memcpy(dst, src, rowBytes);
            dst += texPitch;
            src += rowBytes;
        }
    }
    SDL_UnlockTexture(m_texture);
}

void VideoRenderer::FreeResources() {
    if (m_texture) { SDL_DestroyTexture(m_texture); m_texture = nullptr; }
    if (m_swsCtx)  { sws_freeContext(m_swsCtx);  m_swsCtx  = nullptr; }
    m_rgbBuffer.clear();
    m_texW = m_texH = 0;
}
