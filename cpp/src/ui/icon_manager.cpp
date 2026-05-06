#include "icon_manager.h"
#include <cstdio>
#include <windows.h>

#define STB_IMAGE_IMPLEMENTATION
#include "../../third_party/stb_image.h"
#undef STB_IMAGE_IMPLEMENTATION

#include <SDL2/SDL.h>

SDL_Texture* IconManager::LoadPNG(const char* filePath, SDL_Renderer* renderer) {
    int w, h, channels;
    unsigned char* data = stbi_load(filePath, &w, &h, &channels, 4); // force RGBA
    if (!data) {
        fprintf(stderr, "[IconManager] Failed to load: %s\n", filePath);
        return nullptr;
    }

    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
        data, w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888);
    if (!surface) {
        stbi_image_free(data);
        return nullptr;
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    stbi_image_free(data);

    if (!texture) {
        fprintf(stderr, "[IconManager] Failed to create texture: %s\n", filePath);
        return nullptr;
    }
    return texture;
}

bool IconManager::LoadAll(const char* iconDir, SDL_Renderer* renderer) {
    DestroyAll();

    const char* iconNames[] = {
        "play", "stop", "next", "prev", "volume", "folder", "file", "home", "setting"
    };

    for (const char* name : iconNames) {
        char path[512];
        snprintf(path, sizeof(path), "%s\\%s.png", iconDir, name);
        SDL_Texture* tex = LoadPNG(path, renderer);
        if (tex) {
            m_icons[name] = tex;
            fprintf(stderr, "[IconManager] Loaded: %s\n", path);
        } else {
            fprintf(stderr, "[IconManager] Note: %s not found, using fallback\n", path);
        }
    }
    return true;
}

SDL_Texture* IconManager::Get(const char* name) const {
    auto it = m_icons.find(name);
    if (it != m_icons.end())
        return it->second;
    return nullptr;
}

void IconManager::DestroyAll() {
    for (auto& pair : m_icons) {
        if (pair.second) SDL_DestroyTexture(pair.second);
    }
    m_icons.clear();
}
