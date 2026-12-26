#include "common/gui/lumina_theme.h"

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace lumina::gui {
namespace {

const ImVec4 kAccentDark  = ImVec4(0.298f, 0.553f, 0.965f, 1.00f);  // #4C8DF6
const ImVec4 kAccentLight = ImVec4(0.231f, 0.510f, 0.965f, 1.00f);  // #3B82F6

ImVec4 g_accent = kAccentDark;

ImVec4 with_alpha(const ImVec4& color, float alpha) {
    return ImVec4(color.x, color.y, color.z, alpha);
}

// Windows accent color (used to tint the UI when it is available).
bool system_accent_color(ImVec4& out) {
#ifdef _WIN32
    DWORD color = 0;
    BOOL  opaque = FALSE;
    if (SUCCEEDED(DwmGetColorizationColor(&color, &opaque))) {
        out = ImVec4((float) ((color >> 16) & 0xFF) / 255.0f,
                     (float) ((color >> 8) & 0xFF) / 255.0f,
                     (float) (color & 0xFF) / 255.0f, 1.0f);
        return true;
    }
#else
    (void) out;
#endif
    return false;
}

// Keep the accent readable: lighten very dark tones for the dark palette and
// darken very light ones for the light palette.
ImVec4 clamp_accent(ImVec4 c, bool dark) {
    const float lum = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
    if (dark && lum < 0.40f) {
        const float t = (0.40f - lum) / std::max(0.0001f, 1.0f - lum);
        c.x += (1.0f - c.x) * t;
        c.y += (1.0f - c.y) * t;
        c.z += (1.0f - c.z) * t;
    } else if (!dark && lum > 0.62f) {
        const float t = (lum - 0.62f) / std::max(0.0001f, lum);
        c.x *= 1.0f - t;
        c.y *= 1.0f - t;
        c.z *= 1.0f - t;
    }
    return c;
}

void apply_common_metrics(ImGuiStyle& style) {
    style.WindowPadding      = ImVec2(14.0f, 14.0f);
    style.FramePadding       = ImVec2(10.0f, 6.0f);
    style.CellPadding        = ImVec2(8.0f, 5.0f);
    style.ItemSpacing        = ImVec2(10.0f, 9.0f);
    style.ItemInnerSpacing   = ImVec2(8.0f, 6.0f);
    style.TouchExtraPadding  = ImVec2(0.0f, 0.0f);
    style.IndentSpacing      = 22.0f;
    style.ScrollbarSize      = 14.0f;
    style.GrabMinSize        = 12.0f;

    style.WindowBorderSize   = 1.0f;
    style.ChildBorderSize    = 1.0f;
    style.PopupBorderSize    = 1.0f;
    style.FrameBorderSize    = 0.0f;
    style.TabBorderSize      = 0.0f;

    style.WindowRounding     = 10.0f;
    style.ChildRounding      = 10.0f;
    style.FrameRounding      = 7.0f;
    style.PopupRounding      = 8.0f;
    style.ScrollbarRounding  = 8.0f;
    style.GrabRounding       = 6.0f;
    style.TabRounding        = 8.0f;

    style.WindowTitleAlign   = ImVec2(0.0f, 0.5f);
    style.WindowMenuButtonPosition = ImGuiDir_None;
    style.SeparatorTextBorderSize = 2.0f;
    style.SeparatorTextAlign = ImVec2(0.0f, 0.5f);
    style.SeparatorTextPadding = ImVec2(20.0f, 4.0f);
    style.ButtonTextAlign    = ImVec2(0.5f, 0.5f);
}

void apply_dark() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    apply_common_metrics(style);

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text]                  = ImVec4(0.902f, 0.918f, 0.957f, 1.00f);
    c[ImGuiCol_TextDisabled]          = ImVec4(0.471f, 0.510f, 0.580f, 1.00f);
    c[ImGuiCol_WindowBg]              = ImVec4(0.078f, 0.086f, 0.106f, 1.00f);
    c[ImGuiCol_ChildBg]               = ImVec4(0.086f, 0.098f, 0.122f, 1.00f);
    c[ImGuiCol_PopupBg]               = ImVec4(0.106f, 0.122f, 0.153f, 0.98f);
    c[ImGuiCol_Border]                = ImVec4(0.165f, 0.188f, 0.231f, 1.00f);
    c[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_FrameBg]               = ImVec4(0.118f, 0.137f, 0.176f, 1.00f);
    c[ImGuiCol_FrameBgHovered]        = ImVec4(0.149f, 0.173f, 0.220f, 1.00f);
    c[ImGuiCol_FrameBgActive]         = ImVec4(0.176f, 0.208f, 0.259f, 1.00f);
    c[ImGuiCol_TitleBg]               = ImVec4(0.106f, 0.122f, 0.153f, 1.00f);
    c[ImGuiCol_TitleBgActive]         = ImVec4(0.125f, 0.149f, 0.196f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed]      = ImVec4(0.086f, 0.098f, 0.122f, 1.00f);
    c[ImGuiCol_MenuBarBg]             = ImVec4(0.086f, 0.098f, 0.122f, 1.00f);
    c[ImGuiCol_ScrollbarBg]           = ImVec4(0.078f, 0.086f, 0.106f, 1.00f);
    c[ImGuiCol_ScrollbarGrab]         = ImVec4(0.204f, 0.231f, 0.290f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.259f, 0.298f, 0.369f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive]   = g_accent;
    c[ImGuiCol_CheckMark]             = g_accent;
    c[ImGuiCol_SliderGrab]            = g_accent;
    c[ImGuiCol_SliderGrabActive]      = ImVec4(0.420f, 0.639f, 1.000f, 1.00f);
    c[ImGuiCol_Button]                = ImVec4(0.137f, 0.165f, 0.216f, 1.00f);
    c[ImGuiCol_ButtonHovered]         = ImVec4(0.176f, 0.216f, 0.290f, 1.00f);
    c[ImGuiCol_ButtonActive]          = g_accent;
    c[ImGuiCol_Header]                = ImVec4(0.137f, 0.165f, 0.216f, 1.00f);
    c[ImGuiCol_HeaderHovered]         = ImVec4(0.176f, 0.216f, 0.290f, 1.00f);
    c[ImGuiCol_HeaderActive]          = g_accent;
    c[ImGuiCol_Separator]             = ImVec4(0.149f, 0.173f, 0.220f, 1.00f);
    c[ImGuiCol_SeparatorHovered]      = g_accent;
    c[ImGuiCol_SeparatorActive]       = g_accent;
    c[ImGuiCol_ResizeGrip]            = ImVec4(0.204f, 0.231f, 0.290f, 0.60f);
    c[ImGuiCol_ResizeGripHovered]     = g_accent;
    c[ImGuiCol_ResizeGripActive]      = g_accent;
    c[ImGuiCol_Tab]                   = ImVec4(0.106f, 0.122f, 0.153f, 1.00f);
    c[ImGuiCol_TabHovered]            = with_alpha(g_accent, 0.85f);
    c[ImGuiCol_TabActive]             = ImVec4(0.165f, 0.247f, 0.388f, 1.00f);
    c[ImGuiCol_TabUnfocused]          = ImVec4(0.094f, 0.106f, 0.133f, 1.00f);
    c[ImGuiCol_TabUnfocusedActive]    = ImVec4(0.125f, 0.149f, 0.196f, 1.00f);
    c[ImGuiCol_PlotLines]             = ImVec4(0.553f, 0.784f, 1.000f, 1.00f);
    c[ImGuiCol_PlotLinesHovered]      = g_accent;
    c[ImGuiCol_PlotHistogram]         = g_accent;
    c[ImGuiCol_PlotHistogramHovered]  = ImVec4(0.420f, 0.639f, 1.000f, 1.00f);
    c[ImGuiCol_TableHeaderBg]         = ImVec4(0.118f, 0.137f, 0.176f, 1.00f);
    c[ImGuiCol_TableBorderStrong]     = ImVec4(0.165f, 0.188f, 0.231f, 1.00f);
    c[ImGuiCol_TableBorderLight]      = ImVec4(0.125f, 0.141f, 0.176f, 1.00f);
    c[ImGuiCol_TableRowBg]            = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_TableRowBgAlt]         = ImVec4(1.00f, 1.00f, 1.00f, 0.022f);
    c[ImGuiCol_TextSelectedBg]        = with_alpha(g_accent, 0.35f);
    c[ImGuiCol_DragDropTarget]        = g_accent;
    c[ImGuiCol_NavHighlight]          = g_accent;
    c[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
    c[ImGuiCol_NavWindowingDimBg]     = ImVec4(0.00f, 0.00f, 0.00f, 0.20f);
    c[ImGuiCol_ModalWindowDimBg]      = ImVec4(0.00f, 0.00f, 0.00f, 0.45f);
}

void apply_light() {
    ImGui::StyleColorsLight();
    ImGuiStyle& style = ImGui::GetStyle();
    apply_common_metrics(style);

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text]                  = ImVec4(0.118f, 0.141f, 0.188f, 1.00f);
    c[ImGuiCol_TextDisabled]          = ImVec4(0.541f, 0.580f, 0.651f, 1.00f);
    c[ImGuiCol_WindowBg]              = ImVec4(0.957f, 0.965f, 0.976f, 1.00f);
    c[ImGuiCol_ChildBg]               = ImVec4(1.000f, 1.000f, 1.000f, 1.00f);
    c[ImGuiCol_PopupBg]               = ImVec4(1.000f, 1.000f, 1.000f, 0.99f);
    c[ImGuiCol_Border]                = ImVec4(0.847f, 0.871f, 0.906f, 1.00f);
    c[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_FrameBg]               = ImVec4(0.929f, 0.941f, 0.961f, 1.00f);
    c[ImGuiCol_FrameBgHovered]        = ImVec4(0.890f, 0.910f, 0.941f, 1.00f);
    c[ImGuiCol_FrameBgActive]         = ImVec4(0.847f, 0.878f, 0.925f, 1.00f);
    c[ImGuiCol_TitleBg]               = ImVec4(0.929f, 0.941f, 0.961f, 1.00f);
    c[ImGuiCol_TitleBgActive]         = ImVec4(0.890f, 0.910f, 0.941f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed]      = ImVec4(0.957f, 0.965f, 0.976f, 1.00f);
    c[ImGuiCol_MenuBarBg]             = ImVec4(0.957f, 0.965f, 0.976f, 1.00f);
    c[ImGuiCol_ScrollbarBg]           = ImVec4(0.957f, 0.965f, 0.976f, 1.00f);
    c[ImGuiCol_ScrollbarGrab]         = ImVec4(0.788f, 0.816f, 0.859f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.706f, 0.741f, 0.796f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive]   = g_accent;
    c[ImGuiCol_CheckMark]             = g_accent;
    c[ImGuiCol_SliderGrab]            = g_accent;
    c[ImGuiCol_SliderGrabActive]      = ImVec4(0.129f, 0.341f, 0.831f, 1.00f);
    c[ImGuiCol_Button]                = ImVec4(0.910f, 0.929f, 0.957f, 1.00f);
    c[ImGuiCol_ButtonHovered]         = ImVec4(0.863f, 0.894f, 0.937f, 1.00f);
    c[ImGuiCol_ButtonActive]          = g_accent;
    c[ImGuiCol_Header]                = ImVec4(0.910f, 0.929f, 0.957f, 1.00f);
    c[ImGuiCol_HeaderHovered]         = ImVec4(0.863f, 0.894f, 0.937f, 1.00f);
    c[ImGuiCol_HeaderActive]          = g_accent;
    c[ImGuiCol_Separator]             = ImVec4(0.847f, 0.871f, 0.906f, 1.00f);
    c[ImGuiCol_SeparatorHovered]      = g_accent;
    c[ImGuiCol_SeparatorActive]       = g_accent;
    c[ImGuiCol_ResizeGrip]            = ImVec4(0.788f, 0.816f, 0.859f, 0.70f);
    c[ImGuiCol_ResizeGripHovered]     = g_accent;
    c[ImGuiCol_ResizeGripActive]      = g_accent;
    c[ImGuiCol_Tab]                   = ImVec4(0.929f, 0.941f, 0.961f, 1.00f);
    c[ImGuiCol_TabHovered]            = with_alpha(g_accent, 0.85f);
    c[ImGuiCol_TabActive]             = ImVec4(1.000f, 1.000f, 1.000f, 1.00f);
    c[ImGuiCol_TabUnfocused]          = ImVec4(0.941f, 0.949f, 0.965f, 1.00f);
    c[ImGuiCol_TabUnfocusedActive]    = ImVec4(0.957f, 0.965f, 0.976f, 1.00f);
    c[ImGuiCol_PlotLines]             = ImVec4(0.129f, 0.341f, 0.831f, 1.00f);
    c[ImGuiCol_PlotLinesHovered]      = g_accent;
    c[ImGuiCol_PlotHistogram]         = g_accent;
    c[ImGuiCol_PlotHistogramHovered]  = ImVec4(0.129f, 0.341f, 0.831f, 1.00f);
    c[ImGuiCol_TableHeaderBg]         = ImVec4(0.929f, 0.941f, 0.961f, 1.00f);
    c[ImGuiCol_TableBorderStrong]     = ImVec4(0.847f, 0.871f, 0.906f, 1.00f);
    c[ImGuiCol_TableBorderLight]      = ImVec4(0.902f, 0.918f, 0.945f, 1.00f);
    c[ImGuiCol_TableRowBg]            = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_TableRowBgAlt]         = ImVec4(0.00f, 0.00f, 0.00f, 0.022f);
    c[ImGuiCol_TextSelectedBg]        = with_alpha(g_accent, 0.28f);
    c[ImGuiCol_DragDropTarget]        = g_accent;
    c[ImGuiCol_NavHighlight]          = g_accent;
    c[ImGuiCol_NavWindowingHighlight] = ImVec4(0.00f, 0.00f, 0.00f, 0.60f);
    c[ImGuiCol_NavWindowingDimBg]     = ImVec4(0.60f, 0.60f, 0.60f, 0.20f);
    c[ImGuiCol_ModalWindowDimBg]      = ImVec4(0.20f, 0.20f, 0.20f, 0.35f);
}

}  // namespace

bool system_prefers_light() {
#ifdef _WIN32
    DWORD value  = 1;
    DWORD size   = sizeof(value);
    const char* key =
        "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    if (RegGetValueA(HKEY_CURRENT_USER, key, "AppsUseLightTheme",
                     RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS) {
        return value != 0;
    }
#endif
    return false;
}

bool is_dark(ThemeMode mode) {
    switch (mode) {
        case ThemeMode::Light: return false;
        case ThemeMode::Dark: return true;
        default: return !system_prefers_light();
    }
}

void apply_theme(ThemeMode mode) {
    const bool dark = is_dark(mode);
    ImVec4 accent;
    if (system_accent_color(accent)) {
        // Follow the Windows accent color ("theme color") for the whole app.
        g_accent = clamp_accent(accent, dark);
    } else {
        g_accent = dark ? kAccentDark : kAccentLight;
    }
    if (dark) {
        apply_dark();
    } else {
        apply_light();
    }
}

ImVec4 accent_color() {
    return g_accent;
}

const char* theme_code(ThemeMode mode) {
    switch (mode) {
        case ThemeMode::Light: return "light";
        case ThemeMode::Dark: return "dark";
        default: return "system";
    }
}

bool theme_from_code(const char* code, ThemeMode& out) {
    if (code == nullptr) return false;
    if (std::strcmp(code, "light") == 0) { out = ThemeMode::Light; return true; }
    if (std::strcmp(code, "dark") == 0) { out = ThemeMode::Dark; return true; }
    if (std::strcmp(code, "system") == 0) { out = ThemeMode::System; return true; }
    return false;
}

}  // namespace lumina::gui
