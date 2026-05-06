#pragma once
#include <cstdint>
#include <vector>
#include <mutex>

struct AVFrame;
struct SwrContext;

extern "C" {
#include <libavutil/avutil.h>
}

class AudioEngine {
public:
    static constexpr int kRingCapacity = 44100 * 2 * 4; // ~4s at 44100 Hz stereo s16

    AudioEngine();
    ~AudioEngine();

    // Device lifecycle
    bool OpenDevice(int sampleRate, int channels);
    void CloseDevice();
    bool IsDeviceOpen() const { return m_deviceId != 0; }

    // Audio data flow
    void PushFrame(AVFrame* frame);
    int  Available() const;
    void Clear();

    // Must be called from SDL audio callback
    int Read(uint8_t* out, int len);
    void ApplyVolume(uint8_t* stream, int len, float volume);

    // Volume control
    void SetVolume(float vol) { m_volume = vol; }

private:
    void FreeSwrContext();

    // Ring buffer
    std::vector<uint8_t> m_buffer;
    int m_readPos  = 0;
    int m_writePos = 0;
    mutable std::mutex m_mutex;

    // SDL audio device
    unsigned int m_deviceId = 0;

    // Resampler
    SwrContext* m_swrCtx = nullptr;
    int m_swrOutRate = 0;
    int m_swrOutCh = 0;

    // Volume (0.0 - 1.0)
    float m_volume = 1.0f;
};
