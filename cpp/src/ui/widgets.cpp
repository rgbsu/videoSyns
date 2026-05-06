#include "widgets.h"
#include "theme.h"
#include "icon_manager.h"
#include "../core/player.h"
#include "../core/audio_engine.h"
#include "../core/video_renderer.h"
#include "../utils/path_utils.h"
#include "imgui.h"
#include <SDL2/SDL.h>
#include <algorithm>
#include <cstdio>
#include <chrono>

// ---- Helpers ----
using Clock = std::chrono::steady_clock;
extern Clock::time_point g_clockBase;
extern double            g_ptsBase;

static void DoSeek(MediaPlayer& player, double seconds, AudioEngine& audio, bool& clockSet) {
    audio.CloseDevice();
    player.Seek(seconds);
    clockSet = false;
}

// ================================================================
// DrawMenuBar
// ================================================================
void DrawMenuBar(PlaylistState& pl, IconManager* icons,
                 SDL_Renderer* renderer, const FontConfig& fonts, bool& running) {
    if (!ImGui::BeginMainMenuBar()) return;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Open File...", "Ctrl+O")) {
            std::string path = OpenFileDialog();
            if (!path.empty() && !HasPath(pl.paths, path)) {
                MediaPlayer tmp;
                if (tmp.OpenFile(path.c_str())) {
                    pl.paths.push_back(path);
                    pl.durations.push_back(tmp.GetDurationMs());
                    pl.thumbnails.push_back(tmp.GenerateThumbnail(renderer));
                    pl.hoverAnims.emplace_back(0.0f, 6.0f);
                    tmp.Close();
                }
            }
        }
        if (ImGui::MenuItem("Open Folder...")) {
            std::string folder = OpenFolderDialog();
            if (!folder.empty()) {
                AddVideosFromFolder(folder, pl.paths, pl.thumbnails,
                                    pl.durations, pl.hoverAnims, renderer);
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", "Alt+F4"))
            running = false;
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Playback")) {
        if (ImGui::MenuItem("Play / Pause", "Space")) {
            // handled in main loop via keyboard shortcut
        }
        ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();
}

// ================================================================
// DrawPlaylistPanel
// ================================================================
void DrawPlaylistPanel(PlaylistState& pl, MediaPlayer& player,
                       AudioEngine& audio, VideoRenderer& videoRenderer,
                       bool& isPlaying, bool& clockSet,
                       SDL_Renderer* renderer, const FontConfig& fonts, float dt,
                       float dispW, float dispH, float menuH, float ctrlH) {
    const float LIST_W = 230;
    ImGui::SetNextWindowPos(ImVec2(dispW - LIST_W, menuH));
    ImGui::SetNextWindowSize(ImVec2(LIST_W, dispH - menuH - ctrlH));
    ImGui::Begin("Playlist", nullptr,
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse);

    const int COLS = 2;
    const float THUMB_W = (LIST_W - 24) / COLS;
    const float THUMB_H = THUMB_W * 9.0f / 16.0f;
    const float THUMB_SPACING = 8.0f;
    const float CIRCLE_R = 11.0f;

    ImGui::BeginGroup();
    {
        int removeIdx = -1;
        ImVec2 groupStart = ImGui::GetCursorScreenPos();

        for (int i = 0; i < (int)pl.paths.size(); i++) {
            int col = i % COLS;
            int row = i / COLS;

            ImVec2 cellMin(groupStart.x + col * (THUMB_W + THUMB_SPACING),
                           groupStart.y + row * (THUMB_H + THUMB_SPACING));
            ImVec2 cellMax(cellMin.x + THUMB_W, cellMin.y + THUMB_H);

            ImGui::PushID(i);
            ImGui::SetCursorScreenPos(cellMin);
            bool clicked = ImGui::InvisibleButton("##thumb", ImVec2(THUMB_W, THUMB_H));

            ImDrawList* dl = ImGui::GetWindowDrawList();
            bool isHovered = ImGui::IsItemHovered();
            bool isSelected = pl.selectedSet.count(i) > 0;

            // Background + thumbnail
            dl->AddRectFilled(cellMin, cellMax, CYBER_SURFACE, 4.0f);
            SDL_Texture* thumbTex = (i < (int)pl.thumbnails.size()) ? pl.thumbnails[i] : nullptr;
            if (thumbTex) {
                dl->AddImageRounded((ImTextureID)(intptr_t)thumbTex, cellMin, cellMax,
                                    ImVec2(0,0), ImVec2(1,1), IM_COL32_WHITE, 4.0f);
            } else {
                dl->AddRectFilled(cellMin, cellMax, IM_COL32(30, 30, 42, 255), 4.0f);
                dl->AddText(ImVec2(cellMin.x + (THUMB_W - 20)*0.5f, cellMin.y + (THUMB_H - 12)*0.5f),
                            CYBER_TEXT_DIM, "...");
            }

            // Animated hover
            if (i < (int)pl.hoverAnims.size()) {
                pl.hoverAnims[i].SetTarget(isHovered ? 1.0f : 0.0f);
                pl.hoverAnims[i].Update(dt);
                float ha = pl.hoverAnims[i].current;
                if (ha > 0.005f) {
                    dl->AddRectFilled(cellMin, cellMax,
                                      IM_COL32(0, 200, 255, (int)(ha * 25.0f)), 4.0f);
                    dl->AddRect(cellMin, cellMax,
                                IM_COL32(0, 200, 255, (int)(ha * 120.0f)), 4.0f, 0, 1.5f);
                }
            }

            // Selection glow
            if (isSelected) {
                float pulse = 0.5f + 0.5f * sinf(ImGui::GetTime() * 3.5f);
                int glowA = (int)(pulse * 160.0f);
                dl->AddRect(ImVec2(cellMin.x - 2, cellMin.y - 2),
                            ImVec2(cellMax.x + 2, cellMax.y + 2),
                            IM_COL32(0, 200, 255, glowA / 3), 6.0f, 0, 2.5f);
                dl->AddRect(cellMin, cellMax, CYBER_CYAN, 4.0f, 0, 2.0f);
            }

            // Selection circle
            ImVec2 circleCtr(cellMax.x - CIRCLE_R - 6, cellMin.y + CIRCLE_R + 6);
            if (isSelected) {
                int orderIdx = -1;
                for (int o = 0; o < (int)pl.selectedOrder.size(); o++) {
                    if (pl.selectedOrder[o] == i) { orderIdx = o + 1; break; }
                }
                dl->AddCircleFilled(circleCtr, CIRCLE_R, CYBER_CYAN);
                if (orderIdx > 0) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "%d", orderIdx);
                    ImVec2 ts = ImGui::CalcTextSize(buf);
                    dl->AddText(ImVec2(circleCtr.x - ts.x*0.5f, circleCtr.y - ts.y*0.5f),
                                IM_COL32(255,255,255,255), buf);
                }
            } else {
                dl->AddCircle(circleCtr, CIRCLE_R, IM_COL32(200,200,200,180), 0, 2.0f);
            }

            // Duration badge
            int64_t durMs = (i < (int)pl.durations.size()) ? pl.durations[i] : 0;
            if (durMs <= 0 && i == pl.activeIndex && player.IsOpen()) {
                durMs = player.GetDurationMs();
            }
            if (durMs > 0) {
                int h = (int)(durMs / 3600000);
                int m = (int)((durMs % 3600000) / 60000);
                int s = (int)((durMs % 60000) / 1000);
                char durBuf[16];
                if (h > 0) snprintf(durBuf, sizeof(durBuf), "%d:%02d:%02d", h, m, s);
                else        snprintf(durBuf, sizeof(durBuf), "%02d:%02d", m, s);
                if (fonts.caption) ImGui::PushFont(fonts.caption);
                ImVec2 bMin(cellMax.x - 52, cellMax.y - 22);
                ImVec2 bMax(cellMax.x - 4,  cellMax.y - 4);
                dl->AddRectFilled(bMin, bMax, CYBER_BADGE_BG, 3.0f);
                dl->AddText(ImVec2(bMin.x + 5, bMin.y + 2),
                            IM_COL32(255,255,255,255), durBuf);
                if (fonts.caption) ImGui::PopFont();
            }

            // Click: toggle selection
            if (clicked) {
                bool shift = (SDL_GetModState() & KMOD_SHIFT) != 0;
                if (shift && !pl.selectedOrder.empty()) {
                    int lastSel = pl.selectedOrder.back();
                    int s = std::min(lastSel, i), e = std::max(lastSel, i);
                    pl.selectedSet.clear();
                    pl.selectedOrder.clear();
                    for (int j = s; j <= e; j++) {
                        pl.selectedSet.insert(j);
                        pl.selectedOrder.push_back(j);
                    }
                } else {
                    if (pl.selectedSet.count(i)) {
                        pl.selectedSet.erase(i);
                        for (auto it = pl.selectedOrder.begin(); it != pl.selectedOrder.end(); ++it) {
                            if (*it == i) { pl.selectedOrder.erase(it); break; }
                        }
                    } else {
                        pl.selectedSet.insert(i);
                        pl.selectedOrder.push_back(i);
                    }
                }
            }

            // Double-click: play
            if (ImGui::IsMouseDoubleClicked(0) && isHovered) {
                if (player.OpenFile(pl.paths[i].c_str())) {
                    pl.activeIndex = i;
                    isPlaying = true;
                    audio.Clear();
                    videoRenderer.FreeResources();
                    audio.CloseDevice();
                }
                pl.selectedSet.clear();
                pl.selectedOrder.clear();
                pl.selectedSet.insert(i);
                pl.selectedOrder.push_back(i);
            }

            // Right-click context menu
            if (ImGui::BeginPopupContextItem("##ctx")) {
                if (ImGui::MenuItem("Remove")) removeIdx = i;
                ImGui::EndPopup();
            }

            // Middle-click: remove
            if (isHovered && ImGui::IsMouseClicked(2))
                removeIdx = i;

            ImGui::PopID();
        }

        // Click empty space → clear selection
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0) && !ImGui::IsAnyItemHovered()) {
            pl.selectedSet.clear();
            pl.selectedOrder.clear();
        }

        // Remove handler
        if (removeIdx >= 0) {
            if (removeIdx < (int)pl.thumbnails.size()) {
                if (pl.thumbnails[removeIdx]) SDL_DestroyTexture(pl.thumbnails[removeIdx]);
                pl.thumbnails.erase(pl.thumbnails.begin() + removeIdx);
            }
            if (removeIdx < (int)pl.durations.size())
                pl.durations.erase(pl.durations.begin() + removeIdx);
            if (removeIdx < (int)pl.hoverAnims.size())
                pl.hoverAnims.erase(pl.hoverAnims.begin() + removeIdx);
            pl.paths.erase(pl.paths.begin() + removeIdx);
            pl.selectedSet.erase(removeIdx);
            pl.selectedOrder.erase(
                std::remove(pl.selectedOrder.begin(), pl.selectedOrder.end(), removeIdx),
                pl.selectedOrder.end());
            for (auto& sel : pl.selectedOrder) if (sel > removeIdx) sel--;
            pl.selectedSet.clear();
            for (int s : pl.selectedOrder) pl.selectedSet.insert(s);
            if (pl.activeIndex == removeIdx) {
                player.Close();
                videoRenderer.FreeResources();
                pl.activeIndex = -1;
                isPlaying = false;
            } else if (pl.activeIndex > removeIdx) {
                pl.activeIndex--;
            }
        }
    }
    ImGui::EndGroup();

    if (pl.paths.empty()) {
        ImVec2 rgn = ImGui::GetContentRegionAvail();
        ImGui::SetCursorPos(ImVec2(rgn.x * 0.1f, rgn.y * 0.4f));
        ImGui::TextDisabled("Drop files here or\nFile > Open");
    }
    ImGui::End();
}

// ================================================================
// DrawVideoArea
// ================================================================
void DrawVideoArea(MediaPlayer& player, VideoRenderer& videoRenderer,
                   AnimValue& overlayAnim, bool& isPlaying, bool& clockSet,
                   AudioEngine& audio, const FontConfig& fonts, float dt,
                   float dispW, float dispH, float menuH, float ctrlH,
                   double curSec, double totalSec) {
    const float LIST_W = 230;
    ImGui::SetNextWindowPos(ImVec2(0, menuH));
    ImGui::SetNextWindowSize(ImVec2(dispW - LIST_W, dispH - menuH - ctrlH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##VideoArea", nullptr,
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        ImVec2 rgn = ImGui::GetContentRegionAvail();
        if (player.IsOpen()) {
            const VideoInfo& info = player.GetVideoInfo();
            int imgW = info.width  > 0 ? info.width  : 640;
            int imgH = info.height > 0 ? info.height : 360;
            float scale = std::min(rgn.x / imgW, rgn.y / imgH);
            ImVec2 imgSz(imgW * scale, imgH * scale);
            ImVec2 off((rgn.x - imgSz.x) * 0.5f, (rgn.y - imgSz.y) * 0.5f);

            ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + off.x,
                                       ImGui::GetCursorPosY() + off.y));

            ImGui::InvisibleButton("##videoFrame", imgSz);
            ImVec2 tl = ImGui::GetItemRectMin();
            ImVec2 br = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            bool vidHovered = ImGui::IsItemHovered();

            // Video texture
            SDL_Texture* tex = videoRenderer.GetTexture();
            if (tex && videoRenderer.HasFrame()) {
                dl->AddImageRounded((ImTextureID)(intptr_t)tex, tl, br,
                                    ImVec2(0,0), ImVec2(1,1), IM_COL32_WHITE, 6.0f);
            } else {
                dl->AddRectFilled(tl, br, IM_COL32(8, 8, 14, 255), 6.0f);
                dl->AddRect(tl, br, IM_COL32(40, 40, 60, 255), 6.0f, 0, 1.0f);
                char ov[128];
                snprintf(ov, sizeof(ov), " %s  |  %dx%d  |  %.1f fps  ",
                         info.codec_name.c_str(), info.width, info.height, info.fps);
                dl->AddText(ImVec2(tl.x + 10, tl.y + 8), CYBER_TEXT_DIM, ov);
            }

            // Double-click toggle play/pause
            if (vidHovered && ImGui::IsMouseDoubleClicked(0)) {
                isPlaying = !isPlaying;
                clockSet = false;
                if (isPlaying) {
                    audio.Clear();
                    audio.CloseDevice();
                } else {
                    audio.CloseDevice();
                    audio.Clear();
                }
            }

            // Hover overlay
            overlayAnim.SetTarget(vidHovered ? 1.0f : 0.0f);
            overlayAnim.Update(dt);
            float ovAlpha = overlayAnim.current;
            if (ovAlpha > 0.005f) {
                if (fonts.small) ImGui::PushFont(fonts.small);
                int ovA = (int)(ovAlpha * 180.0f);
                int txtA = (int)(ovAlpha * 220.0f);

                dl->AddRectFilled(ImVec2(tl.x, tl.y), ImVec2(br.x, tl.y + 34.0f),
                                  IM_COL32(0,0,0,ovA), 6.0f, ImDrawFlags_RoundCornersTop);
                const char* fname = FileNameFromPath(
                    player.IsOpen() ? "" : "");
                // Show active file name from pl.paths is not directly accessible here,
                // use the player's internal URL as fallback
                (void)fname;

                // Bottom info bar
                dl->AddRectFilled(ImVec2(tl.x, br.y - 28.0f), ImVec2(br.x, br.y),
                                  IM_COL32(0,0,0,ovA), 6.0f, ImDrawFlags_RoundCornersBottom);
                char infoStr[128];
                snprintf(infoStr, sizeof(infoStr), "%s  |  %dx%d  |  %.1f fps",
                         info.codec_name.c_str(), info.width, info.height, info.fps);
                dl->AddText(ImVec2(tl.x + 12, br.y - 22),
                            IM_COL32(136,136,160,txtA), infoStr);

                std::string timeStr = FormatTime(curSec) + " / " + FormatTime(totalSec);
                ImVec2 ts = ImGui::CalcTextSize(timeStr.c_str());
                dl->AddText(ImVec2(br.x - ts.x - 12, br.y - 22),
                            IM_COL32(200,200,220,txtA), timeStr.c_str());

                if (fonts.small) ImGui::PopFont();
            }

            // HUD corner brackets
            {
                float bLen = 28.0f, bThick = 2.0f;
                int bA = ovAlpha > 0.05f ? 255 : 120;
                ImU32 bCol = IM_COL32(0,200,255,bA);
                // TL
                dl->AddLine(ImVec2(tl.x+4, tl.y+bLen), ImVec2(tl.x+4, tl.y+4), bCol, bThick);
                dl->AddLine(ImVec2(tl.x+4, tl.y+4), ImVec2(tl.x+bLen, tl.y+4), bCol, bThick);
                // TR
                dl->AddLine(ImVec2(br.x-bLen, tl.y+4), ImVec2(br.x-4, tl.y+4), bCol, bThick);
                dl->AddLine(ImVec2(br.x-4, tl.y+4), ImVec2(br.x-4, tl.y+bLen), bCol, bThick);
                // BL
                dl->AddLine(ImVec2(tl.x+4, br.y-bLen), ImVec2(tl.x+4, br.y-4), bCol, bThick);
                dl->AddLine(ImVec2(tl.x+4, br.y-4), ImVec2(tl.x+bLen, br.y-4), bCol, bThick);
                // BR
                dl->AddLine(ImVec2(br.x-bLen, br.y-4), ImVec2(br.x-4, br.y-4), bCol, bThick);
                dl->AddLine(ImVec2(br.x-4, br.y-4), ImVec2(br.x-4, br.y-bLen), bCol, bThick);
            }

            // Scan-line
            if (isPlaying) {
                float scanY = tl.y + fmodf(ImGui::GetTime() * 50.0f, br.y - tl.y);
                dl->AddLine(ImVec2(tl.x, scanY), ImVec2(br.x, scanY),
                            IM_COL32(0, 200, 255, 18), 1.0f);
            }
        } else {
            const char* hint = "Drag & drop a video file here\nor  File > Open...  (Ctrl+O)";
            ImVec2 sz = ImGui::CalcTextSize(hint);
            ImGui::SetCursorPos(ImVec2((rgn.x - sz.x)*0.5f, (rgn.y - sz.y)*0.5f));
            ImGui::TextDisabled("%s", hint);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// ================================================================
// DrawControlBar
// ================================================================
void DrawControlBar(bool& isPlaying, bool& clockSet,
                    MediaPlayer& player, AudioEngine& audio,
                    VideoRenderer& videoRenderer,
                    IconManager* icons, SDL_Renderer* renderer,
                    const FontConfig& fonts,
                    double& curSec, double totalSec,
                    int& volumePct, float dt) {
    const float LIST_W   = 230;
    const float CTRL_H   = 64;
    const float PAD_X    = 18;
    const float PAD_Y    = 12;
    ImGuiIO& io = ImGui::GetIO();
    float dispW = io.DisplaySize.x;
    float dispH = io.DisplaySize.y;

    curSec = player.IsOpen() ? player.GetPositionSeconds() : 0.0;

    ImGui::SetNextWindowPos(ImVec2(0, dispH - CTRL_H));
    ImGui::SetNextWindowSize(ImVec2(dispW - LIST_W, CTRL_H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(PAD_X, PAD_Y));
    ImGui::Begin("##Controls", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus);

    if (fonts.medium) ImGui::PushFont(fonts.medium);
    float fontH = ImGui::GetFontSize();
    float ctrlW = ImGui::GetWindowWidth();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 winTL = ImGui::GetWindowPos();

    // ---- Play / Stop icon ----
    const float BTN_SZ = fontH * 1.7f;
    ImVec2 btnBase = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##playBtn", ImVec2(BTN_SZ, BTN_SZ));
    bool btnHovered = ImGui::IsItemHovered();
    bool btnClicked = ImGui::IsItemClicked();
    ImVec2 btnTL = ImGui::GetItemRectMin();
    ImVec2 btnCtr((btnTL.x + ImGui::GetItemRectMax().x) * 0.5f,
                  (btnTL.y + ImGui::GetItemRectMax().y) * 0.5f);
    float iconS = BTN_SZ * 0.48f;

    if (btnHovered) {
        dl->AddCircle(btnCtr, BTN_SZ * 0.52f, IM_COL32(0, 200, 255, 100), 32, 1.5f);
    }

    SDL_Texture* iconTex = icons ? icons->Get(isPlaying ? "stop" : "play") : nullptr;
    if (iconTex) {
        dl->AddImage((ImTextureID)(intptr_t)iconTex,
                     ImVec2(btnCtr.x - iconS, btnCtr.y - iconS),
                     ImVec2(btnCtr.x + iconS, btnCtr.y + iconS),
                     ImVec2(0,0), ImVec2(1,1),
                     btnHovered ? IM_COL32(255,255,255,255) : IM_COL32(220,235,255,230));
    } else {
        ImU32 fg = btnHovered ? IM_COL32(255,255,255,255) : IM_COL32(180,210,240,230);
        if (isPlaying) {
            float bw = iconS * 0.38f, bh = iconS * 0.65f, gap = iconS * 0.20f;
            dl->AddRectFilled(ImVec2(btnCtr.x - gap - bw, btnCtr.y - bh),
                              ImVec2(btnCtr.x - gap,       btnCtr.y + bh), fg, 2.0f);
            dl->AddRectFilled(ImVec2(btnCtr.x + gap,       btnCtr.y - bh),
                              ImVec2(btnCtr.x + gap + bw,  btnCtr.y + bh), fg, 2.0f);
        } else {
            float tr = iconS * 0.58f, ox = iconS * 0.12f;
            dl->AddTriangleFilled(
                ImVec2(btnCtr.x - tr*0.5f + ox, btnCtr.y - tr),
                ImVec2(btnCtr.x - tr*0.5f + ox, btnCtr.y + tr),
                ImVec2(btnCtr.x + tr*0.8f + ox,  btnCtr.y), fg);
        }
    }

    if (btnClicked) {
        isPlaying = !isPlaying;
        clockSet = false;
        if (isPlaying) { audio.Clear(); audio.CloseDevice(); }
        else           { audio.CloseDevice(); audio.Clear(); }
    }

    // ---- Spacing ----
    float afterBtnX = ImGui::GetItemRectMax().x + 14;
    ImGui::SameLine(0, 0);
    ImGui::SetCursorScreenPos(ImVec2(afterBtnX, btnBase.y));

    // ---- Custom progress slider ----
    float timeW = 80;
    float volW  = 130;
    float sliderStartX = ImGui::GetCursorScreenPos().x;
    float sliderEndX   = winTL.x + ctrlW - PAD_X - timeW - volW;
    float sliderWidth  = sliderEndX - sliderStartX;
    float sliderY      = btnCtr.y;
    float trackH       = 3.0f;
    float dotR         = 5.0f;

    if (sliderWidth > 40) {
        float frac = (totalSec > 0) ? (float)(curSec / totalSec) : 0.0f;
        float fillX = sliderStartX + frac * sliderWidth;

        ImVec2 sliderTL(sliderStartX, sliderY - dotR - 4);
        ImGui::SetCursorScreenPos(sliderTL);
        ImGui::InvisibleButton("##progress", ImVec2(sliderWidth, dotR * 2 + 8));
        bool seekHovered = ImGui::IsItemHovered();
        bool seekActive  = ImGui::IsItemActive();

        // Track
        dl->AddRectFilled(ImVec2(sliderStartX, sliderY - trackH*0.5f),
                          ImVec2(sliderEndX,   sliderY + trackH*0.5f),
                          IM_COL32(60, 60, 80, 180), trackH * 0.5f);
        // Filled
        if (fillX > sliderStartX + 2) {
            dl->AddRectFilled(ImVec2(sliderStartX, sliderY - trackH*0.5f),
                              ImVec2(fillX,         sliderY + trackH*0.5f),
                              IM_COL32(0, 180, 240, 220), trackH * 0.5f);
        }
        // Hover glow
        if (seekHovered || seekActive) {
            dl->AddRectFilled(ImVec2(sliderStartX, sliderY - trackH),
                              ImVec2(sliderEndX,   sliderY + trackH),
                              IM_COL32(0, 200, 255, 40), trackH);
            dotR = 6.5f;
        }
        // Dot
        ImU32 dotCol = (seekHovered || seekActive) ? IM_COL32(0, 230, 255, 255)
                                                    : IM_COL32(0, 180, 240, 220);
        dl->AddCircleFilled(ImVec2(fillX, sliderY), dotR, dotCol, 16);

        // Drag to seek
        if (seekActive && totalSec > 0) {
            ImVec2 mouse = ImGui::GetMousePos();
            float newFrac = std::clamp((mouse.x - sliderStartX) / sliderWidth, 0.0f, 1.0f);
            DoSeek(player, newFrac * totalSec, audio, clockSet);
            if (!isPlaying) {
                for (int i = 0; i < 30; i++) {
                    DecodeResult r = player.DecodeFrame();
                    if (r == DECODE_VIDEO) {
                        AVFrame* vf = player.GetVideoFrame();
                        if (vf) videoRenderer.UpdateFrame(vf, renderer);
                        player.ReleaseVideoFrame();
                        break;
                    }
                    if (r == DECODE_EOF) break;
                    if (r == DECODE_AUDIO) player.ReleaseAudioFrame();
                }
            }
        }
    }

    // ---- Time ----
    float timeX = sliderEndX + 8;
    ImGui::SameLine(0, 0);
    ImGui::SetCursorScreenPos(ImVec2(timeX, btnBase.y));
    if (fonts.small) ImGui::PushFont(fonts.small);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (BTN_SZ - ImGui::GetFontSize()) * 0.5f);
    ImGui::Text("%s / %s", FormatTime(curSec).c_str(), FormatTime(totalSec).c_str());
    if (fonts.small) ImGui::PopFont();

    // ---- Volume: icon + compact horizontal slider ----
    float volStartX = timeX + timeW;
    ImGui::SameLine(0, 0);
    ImGui::SetCursorScreenPos(ImVec2(volStartX, btnBase.y));
    {
        const float VOL_SZ = fontH * 0.85f;

        // Icon
        ImVec2 volBase = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##volIcon", ImVec2(VOL_SZ + 4, BTN_SZ));
        bool visHovered = ImGui::IsItemHovered();
        ImVec2 vTL = ImGui::GetItemRectMin(), vBR = ImGui::GetItemRectMax();
        ImVec2 vCtr((vTL.x + vBR.x)*0.5f, (vTL.y + vBR.y)*0.5f);

        SDL_Texture* volTex = icons ? icons->Get("volume") : nullptr;
        if (volTex) {
            float iS = VOL_SZ * 0.5f;
            dl->AddImage((ImTextureID)(intptr_t)volTex,
                         ImVec2(vCtr.x - iS, vCtr.y - iS),
                         ImVec2(vCtr.x + iS, vCtr.y + iS));
        }

        // Slider
        float vsX = vBR.x + 4, vsW = 58, vsY = vCtr.y;
        ImGui::SameLine(0, 0);
        ImGui::SetCursorScreenPos(ImVec2(vsX, vCtr.y - 10));
        ImGui::InvisibleButton("##volSlider", ImVec2(vsW, 20));
        bool vsHovered = ImGui::IsItemHovered();
        bool vsActive  = ImGui::IsItemActive();
        ImVec2 vsTL = ImGui::GetItemRectMin(), vsBR = ImGui::GetItemRectMax();
        float vsCY = (vsTL.y + vsBR.y)*0.5f;

        float vTrackH = 2.5f;
        dl->AddRectFilled(ImVec2(vsX, vsCY - vTrackH*0.5f),
                          ImVec2(vsX + vsW, vsCY + vTrackH*0.5f),
                          IM_COL32(60, 60, 80, 180), vTrackH * 0.5f);

        float vFillX = vsX + (volumePct / 100.0f) * vsW;
        if (vFillX > vsX + 1) {
            dl->AddRectFilled(ImVec2(vsX, vsCY - vTrackH*0.5f),
                              ImVec2(vFillX, vsCY + vTrackH*0.5f),
                              IM_COL32(0, 180, 240, 220), vTrackH * 0.5f);
        }

        float vDotR = (vsHovered || vsActive) ? 4.5f : 3.5f;
        dl->AddCircleFilled(ImVec2(vFillX, vsCY), vDotR,
            (vsHovered || vsActive) ? IM_COL32(0, 230, 255, 255) : IM_COL32(0, 180, 240, 200), 16);

        if (vsActive) {
            ImVec2 mouse = ImGui::GetMousePos();
            volumePct = std::clamp((int)((mouse.x - vsX) / vsW * 100), 0, 100);
            audio.SetVolume(volumePct / 100.0f);
        }
        if ((visHovered || vsHovered) && io.MouseWheel != 0.0f) {
            volumePct = std::clamp(volumePct + (int)(io.MouseWheel * 5.0f), 0, 100);
            audio.SetVolume(volumePct / 100.0f);
        }
    }

    if (fonts.medium) ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleVar(2);
}
