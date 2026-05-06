#pragma once
#include "imgui.h"

// Cyberpunk color palette
static constexpr ImU32 CYBER_BG        = IM_COL32(11,  11,  18,  255);
static constexpr ImU32 CYBER_SURFACE   = IM_COL32(20,  20,  32,  255);
static constexpr ImU32 CYBER_CYAN      = IM_COL32(0,   200, 255, 255);
static constexpr ImU32 CYBER_CYAN_DIM  = IM_COL32(0,   200, 255, 100);
static constexpr ImU32 CYBER_TEXT      = IM_COL32(232, 232, 240, 255);
static constexpr ImU32 CYBER_TEXT_DIM  = IM_COL32(136, 136, 160, 255);
static constexpr ImU32 CYBER_BADGE_BG  = IM_COL32(0,   0,   0,   190);

// Named font sizes — customize each independently
struct FontConfig {
    ImFont* caption = nullptr;   // small labels, badges
    ImFont* small   = nullptr;   // volume popup, hints
    ImFont* body    = nullptr;   // general UI, time, menus
    ImFont* medium  = nullptr;   // control bar, playlist
    ImFont* large   = nullptr;   // headings, overlays
};

void ApplyCyberpunkTheme();
