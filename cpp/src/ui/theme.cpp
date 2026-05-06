#include "theme.h"

void ApplyCyberpunkTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding    = 8;
    s.FrameRounding     = 6;
    s.GrabRounding      = 5;
    s.ScrollbarRounding = 8;
    s.FramePadding      = ImVec2(8, 4);
    s.ItemSpacing       = ImVec2(8, 4);
    s.ItemInnerSpacing  = ImVec2(6, 4);
    s.WindowPadding     = ImVec2(10, 8);
    s.IndentSpacing     = 18;
    s.ScrollbarSize     = 12;
    s.GrabMinSize       = 10;

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]             = ImVec4(0.043f, 0.043f, 0.071f, 1.00f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.078f, 0.078f, 0.118f, 1.00f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.10f,  0.10f,  0.16f,  0.95f);
    c[ImGuiCol_Border]               = ImVec4(0.16f,  0.16f,  0.24f,  0.60f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0.00f,  0.00f,  0.00f,  0.00f);
    c[ImGuiCol_FrameBg]              = ImVec4(0.10f,  0.10f,  0.16f,  0.70f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.15f,  0.15f,  0.24f,  0.80f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.00f,  0.40f,  0.60f,  0.60f);
    c[ImGuiCol_TitleBg]              = ImVec4(0.03f,  0.03f,  0.05f,  1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.05f,  0.05f,  0.10f,  1.00f);
    c[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.03f,  0.03f,  0.05f,  1.00f);
    c[ImGuiCol_MenuBarBg]            = ImVec4(0.03f,  0.03f,  0.05f,  1.00f);
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.05f,  0.05f,  0.08f,  0.50f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.20f,  0.20f,  0.35f,  1.00f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.30f,  0.30f,  0.50f,  1.00f);
    c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.40f,  0.40f,  0.60f,  1.00f);
    c[ImGuiCol_CheckMark]            = ImVec4(0.00f,  0.78f,  1.00f,  1.00f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.00f,  0.78f,  1.00f,  1.00f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(0.30f,  0.90f,  1.00f,  1.00f);
    c[ImGuiCol_Button]               = ImVec4(0.12f,  0.12f,  0.20f,  1.00f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.00f,  0.45f,  0.75f,  0.80f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.00f,  0.60f,  0.95f,  1.00f);
    c[ImGuiCol_Header]               = ImVec4(0.12f,  0.12f,  0.22f,  1.00f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.00f,  0.35f,  0.55f,  0.60f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.00f,  0.55f,  0.85f,  1.00f);
    c[ImGuiCol_Separator]            = ImVec4(0.15f,  0.15f,  0.25f,  0.50f);
    c[ImGuiCol_SeparatorHovered]     = ImVec4(0.00f,  0.70f,  1.00f,  0.70f);
    c[ImGuiCol_SeparatorActive]      = ImVec4(0.00f,  0.70f,  1.00f,  1.00f);
    c[ImGuiCol_ResizeGrip]           = ImVec4(0.00f,  0.78f,  1.00f,  0.25f);
    c[ImGuiCol_ResizeGripHovered]    = ImVec4(0.00f,  0.78f,  1.00f,  0.67f);
    c[ImGuiCol_ResizeGripActive]     = ImVec4(0.00f,  0.78f,  1.00f,  0.95f);
    c[ImGuiCol_Tab]                  = ImVec4(0.08f,  0.08f,  0.14f,  1.00f);
    c[ImGuiCol_TabHovered]           = ImVec4(0.15f,  0.15f,  0.28f,  1.00f);
    c[ImGuiCol_TabActive]            = ImVec4(0.10f,  0.10f,  0.20f,  1.00f);
    c[ImGuiCol_TabUnfocused]         = ImVec4(0.06f,  0.06f,  0.10f,  1.00f);
    c[ImGuiCol_TabUnfocusedActive]   = ImVec4(0.10f,  0.10f,  0.20f,  1.00f);
    c[ImGuiCol_PlotHistogram]        = ImVec4(0.00f,  0.78f,  1.00f,  1.00f);
    c[ImGuiCol_Text]                 = ImVec4(0.91f,  0.91f,  0.94f,  1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.53f,  0.53f,  0.63f,  1.00f);
}
