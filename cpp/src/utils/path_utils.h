#pragma once
#include <string>
#include <vector>
#include <cstdint>

struct SDL_Renderer;
struct SDL_Texture;
struct AnimValue;

// Encoding helpers
std::string WideToUtf8(const wchar_t* wstr);
std::wstring Utf8ToWide(const std::string& u8str);

// File dialogs
std::string OpenFileDialog();
std::string OpenFolderDialog();

// File matching
bool IsVideoFile(const char* ext);
bool HasPath(const std::vector<std::string>& playlist, const std::string& path);
const char* FileNameFromPath(const char* path);

// Folder scan
void AddVideosFromFolder(const std::string& folderPath,
                         std::vector<std::string>& playlist,
                         std::vector<SDL_Texture*>& thumbnails,
                         std::vector<int64_t>& durations,
                         std::vector<AnimValue>& hoverAnims,
                         SDL_Renderer* renderer);

// Time formatting
std::string FormatTime(double seconds);
