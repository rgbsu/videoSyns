#include <cstdio>
#include <algorithm>
#include <chrono>
#include <vector>
#include <string>
#include <set>
#include <mutex>

#include <windows.h>
#include <shobjidl.h>

#include <SDL2/SDL.h>

extern "C" {
#include <libavformat/avformat.h>
}

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include "core/player.h"
#include "core/audio_engine.h"
#include "core/video_renderer.h"
#include "ui/theme.h"
#include "ui/animation.h"
#include "ui/icon_manager.h"
#include "ui/widgets.h"
#include "utils/path_utils.h"

using Clock = std::chrono::steady_clock;
Clock::time_point g_clockBase;
double            g_ptsBase;

int main(int argc, char* argv[]) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    // ---- SDL2 ----
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "VideoPlayer", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 720, SDL_WINDOW_RESIZABLE);
    if (!window) { fprintf(stderr, "SDL_CreateWindow error: %s\n", SDL_GetError()); return 1; }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) { fprintf(stderr, "SDL_CreateRenderer error: %s\n", SDL_GetError()); return 1; }

    // ---- ImGui ----
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    // Load named font sizes from Segoe UI (body first = default)
    FontConfig fonts;
    const char* fontPath = "C:\\Windows\\Fonts\\segoeui.ttf";
    fonts.body    = io.Fonts->AddFontFromFileTTF(fontPath, 18.0f);
    fonts.caption = io.Fonts->AddFontFromFileTTF(fontPath, 13.0f);
    fonts.small   = io.Fonts->AddFontFromFileTTF(fontPath, 15.0f);
    fonts.medium  = io.Fonts->AddFontFromFileTTF(fontPath, 22.0f);
    fonts.large   = io.Fonts->AddFontFromFileTTF(fontPath, 28.0f);

    if (!fonts.body) {
        io.Fonts->AddFontDefault();
        fonts = {};
    }

    ApplyCyberpunkTheme();

    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    // ---- Core ----
    MediaPlayer    player;
    AudioEngine    audio;
    VideoRenderer  videoRenderer;

    // ---- Icons ----
    IconManager iconManager;
    iconManager.LoadAll("../icons", renderer);

    // ---- State ----
    PlaylistState playlist;
    AnimValue    videoOverlay(0.0f, 4.0f);
    bool         isPlaying = false;
    bool         clockSet  = false;
    int          volumePct = 100;

    // Command-line auto-open
    if (argc > 1) {
        if (player.OpenFile(argv[1])) {
            playlist.paths.push_back(argv[1]);
            playlist.durations.push_back(player.GetDurationMs());
            playlist.thumbnails.push_back(player.GenerateThumbnail(renderer));
            playlist.hoverAnims.emplace_back(0.0f, 6.0f);
            playlist.activeIndex = 0;
            isPlaying = true;
        }
    }

    // ================================================================
    // Main loop
    // ================================================================
    bool running = true;
    while (running) {
        // ---- Events ----
        SDL_Event evt;
        while (SDL_PollEvent(&evt)) {
            if (evt.type == SDL_QUIT) { running = false; continue; }

            // Keyboard shortcuts (before ImGui)
            if (evt.type == SDL_KEYDOWN && evt.key.repeat == 0) {
                bool ctrl = (SDL_GetModState() & KMOD_CTRL) != 0;
                switch (evt.key.keysym.sym) {
                case SDLK_SPACE:
                    isPlaying = !isPlaying;
                    clockSet = false;
                    if (isPlaying && player.IsOpen()) {
                        audio.Clear();
                        audio.CloseDevice();
                    } else {
                        audio.CloseDevice();
                        audio.Clear();
                    }
                    continue;

                case SDLK_o:
                    if (ctrl) {
                        std::string path = OpenFileDialog();
                        if (!path.empty() && !HasPath(playlist.paths, path)) {
                            MediaPlayer tmp;
                            if (tmp.OpenFile(path.c_str())) {
                                playlist.paths.push_back(path);
                                playlist.durations.push_back(tmp.GetDurationMs());
                                playlist.thumbnails.push_back(tmp.GenerateThumbnail(renderer));
                                playlist.hoverAnims.emplace_back(0.0f, 6.0f);
                                tmp.Close();
                            }
                        }
                        continue;
                    }
                    break;

                case SDLK_LEFT:
                    if (player.IsOpen()) {
                        double t = player.GetPositionSeconds() - 5.0;
                        if (t < 0) t = 0;
                        audio.CloseDevice();
                        player.Seek(t);
                        clockSet = false;
                    }
                    continue;

                case SDLK_RIGHT:
                    if (player.IsOpen()) {
                        double t = player.GetPositionSeconds() + 5.0;
                        double dur = player.GetDurationMs() / 1000.0;
                        if (t > dur) t = dur;
                        audio.CloseDevice();
                        player.Seek(t);
                        clockSet = false;
                    }
                    continue;

                case SDLK_ESCAPE:
                    playlist.selectedSet.clear();
                    playlist.selectedOrder.clear();
                    continue;

                case SDLK_a:
                    if (ctrl && !playlist.paths.empty()) {
                        playlist.selectedSet.clear();
                        playlist.selectedOrder.clear();
                        for (int i = 0; i < (int)playlist.paths.size(); i++) {
                            playlist.selectedSet.insert(i);
                            playlist.selectedOrder.push_back(i);
                        }
                    }
                    continue;

                case SDLK_DELETE:
                    if (!playlist.selectedSet.empty() && !playlist.paths.empty()) {
                        std::vector<int> toRemove(playlist.selectedOrder.begin(),
                                                  playlist.selectedOrder.end());
                        std::sort(toRemove.begin(), toRemove.end(), std::greater<int>());
                        for (int idx : toRemove) {
                            if (idx < (int)playlist.thumbnails.size() && playlist.thumbnails[idx])
                                SDL_DestroyTexture(playlist.thumbnails[idx]);
                            playlist.thumbnails.erase(playlist.thumbnails.begin() + idx);
                            if (idx < (int)playlist.durations.size())
                                playlist.durations.erase(playlist.durations.begin() + idx);
                            if (idx < (int)playlist.hoverAnims.size())
                                playlist.hoverAnims.erase(playlist.hoverAnims.begin() + idx);
                            playlist.paths.erase(playlist.paths.begin() + idx);
                            if (playlist.activeIndex == idx) {
                                player.Close();
                                videoRenderer.FreeResources();
                                playlist.activeIndex = -1;
                                isPlaying = false;
                            } else if (playlist.activeIndex > idx) {
                                playlist.activeIndex--;
                            }
                        }
                        playlist.selectedSet.clear();
                        playlist.selectedOrder.clear();
                    }
                    continue;

                case SDLK_n:
                    if (!ctrl && !playlist.paths.empty()) {
                        int nextIdx = (playlist.activeIndex >= 0 &&
                                       playlist.activeIndex < (int)playlist.paths.size() - 1)
                                      ? playlist.activeIndex + 1 : 0;
                        if (player.OpenFile(playlist.paths[nextIdx].c_str())) {
                            playlist.activeIndex = nextIdx;
                            isPlaying = true;
                            clockSet = false;
                            audio.Clear();
                            videoRenderer.FreeResources();
                            audio.CloseDevice();
                        }
                    }
                    continue;

                case SDLK_p:
                    if (!ctrl && !playlist.paths.empty()) {
                        int prevIdx = (playlist.activeIndex > 0)
                                      ? playlist.activeIndex - 1
                                      : (int)playlist.paths.size() - 1;
                        if (player.OpenFile(playlist.paths[prevIdx].c_str())) {
                            playlist.activeIndex = prevIdx;
                            isPlaying = true;
                            clockSet = false;
                            audio.Clear();
                            videoRenderer.FreeResources();
                            audio.CloseDevice();
                        }
                    }
                    continue;

                case SDLK_m:
                    if (!ctrl) {
                        if (volumePct > 0) { volumePct = 0; audio.SetVolume(0.0f); }
                        else               { volumePct = 100; audio.SetVolume(1.0f); }
                    }
                    continue;
                }
            }

            ImGui_ImplSDL2_ProcessEvent(&evt);

            if (evt.type == SDL_DROPFILE) {
                std::string path(evt.drop.file);
                SDL_free(evt.drop.file);
                if (HasPath(playlist.paths, path)) continue;
                MediaPlayer tmp;
                if (tmp.OpenFile(path.c_str())) {
                    playlist.paths.push_back(path);
                    playlist.durations.push_back(tmp.GetDurationMs());
                    playlist.thumbnails.push_back(tmp.GenerateThumbnail(renderer));
                    playlist.hoverAnims.emplace_back(0.0f, 6.0f);
                    tmp.Close();
                }
            }
        }

        // ================================================
        // Playback
        // ================================================
        if (isPlaying && player.IsOpen()) {
            if (!clockSet) {
                g_clockBase = Clock::now();
                g_ptsBase   = player.GetPositionSeconds();
                clockSet    = true;
            }

            int audioFillTarget = 0;
            {
                AudioParams ap = player.GetAudioParams();
                if (ap.sample_rate > 0)
                    audioFillTarget = ap.sample_rate * ap.channels * ap.bytes_per_sample / 2;
            }

            audio.OpenDevice(player.GetAudioParams().sample_rate,
                             player.GetAudioParams().channels);

            if (audio.IsDeviceOpen() && audio.Available() >= audioFillTarget) {
                // SDL audio device auto-unpauses
            }

            for (int i = 0; i < 30; i++) {
                DecodeResult r = player.DecodeFrame();
                if (r == DECODE_EOF) {
                    isPlaying = false;
                    if (!playlist.paths.empty() && playlist.activeIndex >= 0 &&
                        playlist.activeIndex < (int)playlist.paths.size() - 1) {
                        int nextIdx = playlist.activeIndex + 1;
                        if (player.OpenFile(playlist.paths[nextIdx].c_str())) {
                            playlist.activeIndex = nextIdx;
                            isPlaying = true;
                            clockSet = false;
                            audio.Clear();
                            videoRenderer.FreeResources();
                            audio.CloseDevice();
                        }
                    }
                    if (!isPlaying) break;
                    continue;
                }
                if (r == DECODE_VIDEO) {
                    AVFrame* vf = player.GetVideoFrame();
                    if (vf) {
                        double pts = player.GetPositionSeconds();
                        double expected = pts - g_ptsBase;
                        double actual = std::chrono::duration<double>(
                            Clock::now() - g_clockBase).count();
                        double diff = expected - actual;
                        if (diff > 0.001 && diff < 1.0) {
                            SDL_Delay((Uint32)(diff * 1000));
                        } else if (diff > 0.2 || diff < -0.2) {
                            g_clockBase = Clock::now();
                            g_ptsBase   = pts;
                        }
                        videoRenderer.UpdateFrame(vf, renderer);
                    }
                    player.ReleaseVideoFrame();
                    break;
                }
                if (r == DECODE_AUDIO) {
                    AVFrame* af = player.GetAudioFrame();
                    if (af) audio.PushFrame(af);
                    player.ReleaseAudioFrame();
                }
            }
        } else {
            clockSet = false;
        }

        // ---- ImGui Frame ----
        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        float dt = io.DeltaTime;

        const float MENU_H = ImGui::GetFrameHeight();
        const float CTRL_H = 64;
        float dispW = io.DisplaySize.x;
        float dispH = io.DisplaySize.y;

        double curSec   = player.IsOpen() ? player.GetPositionSeconds() : 0.0;
        double totalSec = player.IsOpen() ? player.GetDurationMs() / 1000.0 : 0.0;

        // ---- Draw UI ----
        DrawMenuBar(playlist, &iconManager, renderer, fonts, running);
        DrawPlaylistPanel(playlist, player, audio, videoRenderer,
                          isPlaying, clockSet, renderer, fonts, dt,
                          dispW, dispH, MENU_H, CTRL_H);
        DrawVideoArea(player, videoRenderer, videoOverlay,
                      isPlaying, clockSet, audio, fonts, dt,
                      dispW, dispH, MENU_H, CTRL_H, curSec, totalSec);
        DrawControlBar(isPlaying, clockSet, player, audio, videoRenderer,
                       &iconManager, renderer, fonts, curSec, totalSec, volumePct, dt);

        // ---- Render ----
        ImGui::Render();
        SDL_SetRenderDrawColor(renderer, 10, 10, 10, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    // ---- Cleanup ----
    videoRenderer.FreeResources();
    iconManager.DestroyAll();
    player.Close();
    audio.CloseDevice();

    for (auto& tex : playlist.thumbnails)
        if (tex) SDL_DestroyTexture(tex);

    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    CoUninitialize();
    return 0;
}
