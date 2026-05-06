#pragma once
#include <string>
#include <unordered_map>

struct SDL_Renderer;
struct SDL_Texture;

class IconManager {
public:
    IconManager() = default;
    ~IconManager() { DestroyAll(); }

    // Load all PNG icons from a directory
    bool LoadAll(const char* iconDir, SDL_Renderer* renderer);

    // Get an icon by name (without .png extension), e.g. Get("play")
    SDL_Texture* Get(const char* name) const;

    void DestroyAll();

private:
    SDL_Texture* LoadPNG(const char* filePath, SDL_Renderer* renderer);
    std::unordered_map<std::string, SDL_Texture*> m_icons;
};
