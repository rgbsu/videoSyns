#pragma once
#include <cstdint>
#include <vector>

struct AVFrame;
struct SwsContext;
struct SDL_Renderer;
struct SDL_Texture;

class VideoRenderer {
public:
    VideoRenderer() = default;
    ~VideoRenderer() { FreeResources(); }

    void UpdateFrame(AVFrame* frame, SDL_Renderer* renderer);
    void FreeResources();

    SDL_Texture* GetTexture() const { return m_texture; }
    int GetWidth()  const { return m_texW; }
    int GetHeight() const { return m_texH; }
    bool HasFrame() const { return m_texture != nullptr && m_texW > 0; }

private:
    SDL_Texture* m_texture = nullptr;
    SwsContext*  m_swsCtx  = nullptr;
    std::vector<uint8_t> m_rgbBuffer;
    int m_texW = 0;
    int m_texH = 0;
};
