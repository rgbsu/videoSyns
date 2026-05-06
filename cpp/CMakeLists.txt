cmake_minimum_required(VERSION 3.20)
project(VideoPlayer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)

pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavformat libavcodec libavutil libswscale libswresample)

pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

# ImGui sources
file(GLOB IMGUI_SOURCES
    third_party/imgui/*.cpp
    third_party/imgui/backends/imgui_impl_sdl2.cpp
    third_party/imgui/backends/imgui_impl_sdlrenderer2.cpp
)

# Application sources
file(GLOB_RECURSE APP_SOURCES
    src/*.cpp
    src/core/*.cpp
    src/ui/*.cpp
    src/utils/*.cpp
)

add_executable(video_player
    ${APP_SOURCES}
    ${IMGUI_SOURCES}
)

target_include_directories(video_player PRIVATE
    src
    third_party/imgui
    third_party/imgui/backends
    third_party
)

target_link_libraries(video_player
    PkgConfig::FFMPEG
    PkgConfig::SDL2
    ole32
    uuid
)
