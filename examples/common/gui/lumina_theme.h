#ifndef __LUMINA_GUI_THEME_H__
#define __LUMINA_GUI_THEME_H__

// Light / dark theme handling shared by the Lumina-Artist desktop apps.
//
// The active theme follows the Windows "app mode" setting by default and can
// be overridden from the UI. `apply_theme` rebuilds the Dear ImGui style, so it
// is safe to call again while the application is running.

#include "imgui.h"

namespace lumina::gui {

enum class ThemeMode {
    System,
    Light,
    Dark,
};

// True when the operating system currently prefers a light app theme.
bool system_prefers_light();

// Whether the given mode resolves to the dark palette right now.
bool is_dark(ThemeMode mode);

// Apply style + colors for the given mode to the current ImGui context.
void apply_theme(ThemeMode mode);

// Accent color of the currently applied palette.
ImVec4 accent_color();

// Stable identifiers used by config files / env overrides.
const char* theme_code(ThemeMode mode);
bool theme_from_code(const char* code, ThemeMode& out);

}  // namespace lumina::gui

#endif  // __LUMINA_GUI_THEME_H__
