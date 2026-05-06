#pragma once
#include <vector>
#include <string>
#include <set>
#include <cstdint>
#include "animation.h"
#include "theme.h"

struct SDL_Texture;
struct SDL_Renderer;
struct VideoInfo;
class MediaPlayer;
class AudioEngine;
class VideoRenderer;
class IconManager;

// ---- Playlist State ----
struct PlaylistState {
    std::vector<std::string>   paths;
    std::vector<SDL_Texture*>  thumbnails;
    std::vector<int64_t>       durations;
    std::vector<AnimValue>     hoverAnims;
    std::vector<int>           selectedOrder;
    std::set<int>              selectedSet;
    int activeIndex = -1;
};

// ---- Widget drawing functions ----

// Top menu bar
void DrawMenuBar(PlaylistState& playlist, IconManager* icons,
                 SDL_Renderer* renderer, const FontConfig& fonts, bool& running);

// Playlist sidebar panel
void DrawPlaylistPanel(PlaylistState& playlist, MediaPlayer& player,
                       AudioEngine& audio, VideoRenderer& videoRenderer,
                       bool& isPlaying, bool& clockSet,
                       SDL_Renderer* renderer, const FontConfig& fonts, float dt,
                       float dispW, float dispH, float menuH, float ctrlH);

// Video display area (center)
void DrawVideoArea(MediaPlayer& player, VideoRenderer& videoRenderer,
                   AnimValue& overlayAnim, bool& isPlaying, bool& clockSet,
                   AudioEngine& audio, const FontConfig& fonts, float dt,
                   float dispW, float dispH, float menuH, float ctrlH,
                   double curSec, double totalSec);

// Bottom control bar
void DrawControlBar(bool& isPlaying, bool& clockSet,
                    MediaPlayer& player, AudioEngine& audio,
                    VideoRenderer& videoRenderer,
                    IconManager* icons, SDL_Renderer* renderer,
                    const FontConfig& fonts,
                    double& curSec, double totalSec,
                    int& volumePct, float dt);
