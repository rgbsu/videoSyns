#include "path_utils.h"
#include "../core/player.h"
#include "../ui/animation.h"
#include <windows.h>
#include <shobjidl.h>
#include <cstdio>
#include <cstring>

std::string WideToUtf8(const wchar_t* wstr) {
    int len = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) return "";
    std::string result(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, &result[0], len, nullptr, nullptr);
    return result;
}

std::wstring Utf8ToWide(const std::string& u8str) {
    if (u8str.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, u8str.c_str(), -1, nullptr, 0);
    if (len <= 0) return L"";
    std::wstring result(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, u8str.c_str(), -1, &result[0], len);
    return result;
}

std::string OpenFileDialog() {
    IFileOpenDialog* pDlg = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                                   IID_IFileOpenDialog, (void**)&pDlg);
    if (FAILED(hr)) return "";

    COMDLG_FILTERSPEC rgSpec[] = {
        { L"Video Files", L"*.mp4;*.mkv;*.avi;*.mov;*.wmv;*.flv;*.webm;*.ts;*.m2ts;*.m4v;*.mpg;*.mpeg;*.3gp" },
        { L"All Files", L"*.*" }
    };
    pDlg->SetFileTypes(2, rgSpec);
    pDlg->SetFileTypeIndex(1);

    hr = pDlg->Show(nullptr);
    if (FAILED(hr)) { pDlg->Release(); return ""; }

    IShellItem* pItem = nullptr;
    hr = pDlg->GetResult(&pItem);
    if (FAILED(hr)) { pDlg->Release(); return ""; }

    PWSTR path = nullptr;
    hr = pItem->GetDisplayName(SIGDN_FILESYSPATH, &path);
    if (FAILED(hr)) { pItem->Release(); pDlg->Release(); return ""; }

    std::string result = WideToUtf8(path);
    CoTaskMemFree(path);
    pItem->Release();
    pDlg->Release();
    return result;
}

std::string OpenFolderDialog() {
    IFileOpenDialog* pDlg = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                                   IID_IFileOpenDialog, (void**)&pDlg);
    if (FAILED(hr)) return "";

    DWORD opts;
    pDlg->GetOptions(&opts);
    pDlg->SetOptions(opts | FOS_PICKFOLDERS);

    hr = pDlg->Show(nullptr);
    if (FAILED(hr)) { pDlg->Release(); return ""; }

    IShellItem* pItem = nullptr;
    hr = pDlg->GetResult(&pItem);
    if (FAILED(hr)) { pDlg->Release(); return ""; }

    PWSTR path = nullptr;
    hr = pItem->GetDisplayName(SIGDN_FILESYSPATH, &path);
    if (FAILED(hr)) { pItem->Release(); pDlg->Release(); return ""; }

    std::string result = WideToUtf8(path);
    CoTaskMemFree(path);
    pItem->Release();
    pDlg->Release();
    return result;
}

bool IsVideoFile(const char* ext) {
    static const char* videoExts[] = {
        ".mp4", ".mkv", ".avi", ".mov", ".wmv", ".flv", ".webm",
        ".ts", ".m2ts", ".m4v", ".mpg", ".mpeg", ".3gp"
    };
    for (auto e : videoExts) {
        if (_strnicmp(ext, e, strlen(e)) == 0) return true;
    }
    return false;
}

bool HasPath(const std::vector<std::string>& playlist, const std::string& path) {
    for (auto& p : playlist) {
        if (p == path) return true;
    }
    return false;
}

const char* FileNameFromPath(const char* path) {
    if (!path) return "";
    const char* a = strrchr(path, '/');
    const char* b = strrchr(path, '\\');
    const char* s = a > b ? a : b;
    return s ? s + 1 : path;
}

void AddVideosFromFolder(const std::string& folderPath,
                         std::vector<std::string>& playlist,
                         std::vector<SDL_Texture*>& thumbnails,
                         std::vector<int64_t>& durations,
                         std::vector<AnimValue>& hoverAnims,
                         SDL_Renderer* renderer) {
    std::wstring wFolderPath = Utf8ToWide(folderPath);
    std::wstring searchPath = wFolderPath + L"\\*.*";
    WIN32_FIND_DATAW findData;
    HANDLE hFind = FindFirstFileW(searchPath.c_str(), &findData);
    if (hFind == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "[AddVideosFromFolder] FindFirstFileW failed for: %s\n", folderPath.c_str());
        return;
    }

    int addedCount = 0;
    do {
        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::string fileName = WideToUtf8(findData.cFileName);

        const char* ext = strrchr(fileName.c_str(), '.');
        if (!ext || !IsVideoFile(ext)) continue;

        std::string fullPath = folderPath + "\\" + fileName;
        if (HasPath(playlist, fullPath)) continue;

        MediaPlayer tmp;
        if (tmp.OpenFile(fullPath.c_str())) {
            playlist.push_back(fullPath);
            durations.push_back(tmp.GetDurationMs());
            thumbnails.push_back(tmp.GenerateThumbnail(renderer));
            hoverAnims.emplace_back(0.0f, 6.0f);
            tmp.Close();
            addedCount++;
        } else {
            fprintf(stderr, "[AddVideosFromFolder] Failed to open: %s\n", fullPath.c_str());
        }
    } while (FindNextFileW(hFind, &findData));
    FindClose(hFind);
    fprintf(stderr, "[AddVideosFromFolder] Added %d videos from: %s\n", addedCount, folderPath.c_str());
}

std::string FormatTime(double secs) {
    if (secs < 0) secs = 0;
    int h = (int)secs / 3600;
    int m = ((int)secs % 3600) / 60;
    int s = (int)secs % 60;
    char buf[16];
    if (h > 0)
        snprintf(buf, sizeof(buf), "%d:%02d:%02d", h, m, s);
    else
        snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
    return buf;
}
