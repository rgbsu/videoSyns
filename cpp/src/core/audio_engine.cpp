#include "audio_engine.h"
#include <cstdio>
#include <cstring>

extern "C" {
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
}

#include <SDL2/SDL.h>

// ---- SDL Audio Callback ----
static AudioEngine* g_audioEngine = nullptr;

static void SDLAudioCallback(void*, Uint8* stream, int len) {
    if (!g_audioEngine) {
        SDL_memset(stream, 0, len);
        return;
    }
    int got = g_audioEngine->Read(stream, len);
    if (got < len)
        SDL_memset(stream + got, 0, len - got);
    g_audioEngine->ApplyVolume(stream, got, 1.0f);
}

// ---- AudioEngine Implementation ----

AudioEngine::AudioEngine()
    : m_buffer(kRingCapacity)
{
    g_audioEngine = this;
}

AudioEngine::~AudioEngine() {
    CloseDevice();
    g_audioEngine = nullptr;
}

bool AudioEngine::OpenDevice(int sampleRate, int channels) {
    if (m_deviceId) return true; // already open

    if (sampleRate <= 0) return false;
    if (channels < 1) channels = 2;
    if (channels > 2) channels = 2;

    SDL_AudioSpec want = {};
    want.freq     = sampleRate;
    want.format   = AUDIO_S16SYS;
    want.channels = channels;
    want.samples  = 1024;
    want.callback = SDLAudioCallback;

    SDL_AudioSpec have = {};
    m_deviceId = SDL_OpenAudioDevice(nullptr, 0, &want, &have,
                                      SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!m_deviceId) {
        fprintf(stderr, "SDL_OpenAudioDevice error: %s\n", SDL_GetError());
        return false;
    }
    return true;
}

void AudioEngine::CloseDevice() {
    if (m_deviceId) {
        SDL_CloseAudioDevice(m_deviceId);
        m_deviceId = 0;
    }
    Clear();
    FreeSwrContext();
}

void AudioEngine::Clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_readPos = m_writePos = 0;
}

int AudioEngine::Available() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_writePos >= m_readPos)
        return m_writePos - m_readPos;
    return kRingCapacity - m_readPos + m_writePos;
}

int AudioEngine::Read(uint8_t* out, int len) {
    std::lock_guard<std::mutex> lock(m_mutex);
    int avail = Available();
    if (len > avail) len = avail;
    if (len <= 0) return 0;

    int part1 = kRingCapacity - m_readPos;
    if (len <= part1) {
        memcpy(out, &m_buffer[m_readPos], len);
    } else {
        memcpy(out, &m_buffer[m_readPos], part1);
        memcpy(out + part1, &m_buffer[0], len - part1);
    }
    m_readPos = (m_readPos + len) % kRingCapacity;
    return len;
}

void AudioEngine::ApplyVolume(uint8_t* stream, int len, float /*unused*/) {
    if (m_volume > 0.999f) return;

    int16_t* samples = (int16_t*)stream;
    int count = len / 2;
    for (int i = 0; i < count; i++) {
        int32_t v = (int32_t)(samples[i] * m_volume);
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        samples[i] = (int16_t)v;
    }
}

void AudioEngine::PushFrame(AVFrame* frame) {
    int outRate = frame->sample_rate;
    int outCh   = frame->ch_layout.nb_channels;
    if (outCh > 2) outCh = 2;

    AVChannelLayout outLayout;
    av_channel_layout_default(&outLayout, outCh);

    if (!m_swrCtx || outRate != m_swrOutRate || outCh != m_swrOutCh) {
        FreeSwrContext();
        swr_alloc_set_opts2(&m_swrCtx,
            &outLayout, AV_SAMPLE_FMT_S16, outRate,
            &frame->ch_layout, (AVSampleFormat)frame->format, frame->sample_rate,
            0, nullptr);
        if (m_swrCtx) swr_init(m_swrCtx);
        m_swrOutRate = outRate;
        m_swrOutCh   = outCh;
    }

    av_channel_layout_uninit(&outLayout);
    if (!m_swrCtx) return;

    int maxOutSamples = frame->nb_samples + 256;
    int maxOutBytes   = maxOutSamples * outCh * 2;
    std::vector<uint8_t> tmp(maxOutBytes);

    uint8_t* outPtr = tmp.data();
    int actualOutSamples = swr_convert(m_swrCtx, &outPtr, maxOutSamples,
                                        (const uint8_t**)frame->data, frame->nb_samples);
    if (actualOutSamples > 0) {
        int actualBytes = actualOutSamples * outCh * 2;
        // Write to ring buffer
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            int free = kRingCapacity - Available() - 1;
            if (actualBytes > free) actualBytes = free;
            if (actualBytes <= 0) return;
            int part1 = kRingCapacity - m_writePos;
            if (actualBytes <= part1) {
                memcpy(&m_buffer[m_writePos], tmp.data(), actualBytes);
            } else {
                memcpy(&m_buffer[m_writePos], tmp.data(), part1);
                memcpy(&m_buffer[0], tmp.data() + part1, actualBytes - part1);
            }
            m_writePos = (m_writePos + actualBytes) % kRingCapacity;
        }
    }
}

void AudioEngine::FreeSwrContext() {
    if (m_swrCtx) {
        swr_free(&m_swrCtx);
        m_swrCtx = nullptr;
    }
    m_swrOutRate = 0;
    m_swrOutCh = 0;
}
