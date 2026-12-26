#ifndef __LUMINA_GUI_HOST_H__
#define __LUMINA_GUI_HOST_H__

// Reusable Win32 + Direct3D 11 + Dear ImGui host for the Lumina-Artist apps.
//
// `run` owns the window, the swap chain and the ImGui context, and calls the
// application's `draw` callback once per frame. It also routes drag-and-drop,
// resize, DPI, theme-change and font-reload handling.
//
// `run_self_test` renders a few frames entirely in memory (no window, no
// device) so the UI can be exercised in CI / batch scripts.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "common/gui/lumina_i18n.h"
#include "common/gui/lumina_theme.h"
#include "imgui.h"

namespace lumina::gui {

// Active color scheme. `System` keeps following the OS setting.
ThemeMode theme_mode();
void set_theme_mode(ThemeMode mode);

// Change the UI language and rebuild the font atlas on the next frame.
void set_ui_lang(Lang lang);

// Ask the windowed application to exit.
void request_close();

// Native file / folder pickers. Return an empty string when cancelled, or when
// the host runs headless (self-test mode).
std::string open_file_dialog(const char* title, const char* filter);
std::string save_file_dialog(const char* title, const char* filter, const char* default_ext);
std::string open_folder_dialog(const char* title);

// Lazily-uploaded RGBA preview image. `set` may be called every frame; the
// texture is only recreated when the dimensions or pixel data change.
class PreviewTexture {
public:
    void set(int width, int height, const std::vector<uint8_t>& rgba);
    void set(int width, int height, const uint8_t* rgba, size_t bytes);
    void clear();

    ImTextureID texture() const;
    int width() const { return width_; }
    int height() const { return height_; }
    bool empty() const { return texture_ == nullptr; }

private:
    int width_  = 0;
    int height_ = 0;
    void* texture_ = nullptr;  // ID3D11ShaderResourceView*
};

struct App {
    std::string class_name = "LuminaGui";
    std::string title      = "Lumina";
    int width              = 1280;
    int height             = 860;

    // Called once per frame between NewFrame() and Render().
    std::function<void()> draw;

    // Called when a file/folder is dropped on the window.
    std::function<void(const std::string&)> on_drop;
};

// Run the windowed application. Blocks until the window is closed.
int run(const App& app);

// Shared footer for both "About" pages: primary third-party libraries,
// licenses and project links (the full list lives in README.md and
// thirdparty/README.md). This is attribution, not a usage guide.
void draw_about_credits();

// Logo embedded as resource id 102. Returns null in headless self-test mode or
// when the host executable has no About resource.
ImTextureID about_logo_texture();

// Larger bold face used for the application name on the About page. Falls back
// to the regular UI font when no bold Windows font is available.
ImFont* about_title_font();

// Current UI scale factor derived from the loaded font size.
float ui_scale();

// Primary (accent-colored) action button.
bool accent_button(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f), bool enabled = true);

// Text input with a trailing "Browse..." button. Returns true when the buffer
// changed (either by typing or by picking a file/folder).
bool path_field(const char* id, char* buffer, size_t size, const char* browse_title,
                const char* filter, bool folder);

// Vector icon drawn next to a sidebar navigation entry. Icons are rendered with
// ImDrawList primitives instead of a font so they stay identical in English and
// Chinese builds and never fall back to tofu boxes.
enum class NavIcon {
    Image,     // generation / preview
    Archive,   // compression
    Sparkle,   // training
    Layers,    // dataset
    Sliders,   // parameters / config
    Info,      // about
};

// One full-width sidebar navigation row. Returns true when clicked. When
// `collapsed` is set only the icon is drawn and the label becomes a tooltip.
bool nav_item(const char* label, NavIcon icon, bool selected, bool collapsed = false);

// Width of the sidebar column in pixels for the current font/DPI scale.
float sidebar_width(bool collapsed = false);

// Parameter-card field helpers. The cards live in a narrow column, so the field
// label is drawn on its own line above the control instead of to the right.
// The control itself must then be drawn with a hidden "##" id.
void field_label(const char* text);

// Sets the width of the next control to `slot_width` (or the remaining content
// width when <= 0). InputInt / InputFloat already reserve room for their `-` /
// `+` buttons inside this width, so the whole field stays inside the slot.
void set_field_width(float slot_width = -1.0f);

// Frame-rate-independent exponential smoothing toward `target`. `speed` is
// roughly in 1/seconds (larger is snappier). Uses the current frame delta time.
float damp(float current, float target, float speed);

// Persistent per-window animated value: stores a float under `id`, moves it
// toward `target` and returns the new value. `initial` seeds the first frame.
float animate_value(ImGuiID id, float target, float speed, float initial = 0.0f);

// Square icon button with a single chevron, used by the sidebar collapse
// toggle. `point_right` means "expand", otherwise "collapse". `size <= 0` uses
// the frame height.
bool collapse_button(bool point_right, float size = 0.0f);

// Headless UI smoke test: initializes language, theme and fonts, renders
// `frames` frames with the real draw callback and verifies draw data was
// produced. No window is created. Returns 0 on success.
int run_self_test(App app, int frames = 3, bool verbose = false);

// Tab index requested through LUMINA_UI_TAB during `run_self_test` (used to
// exercise non-default tabs), or -1 otherwise.
int requested_tab();

}  // namespace lumina::gui

#endif  // __LUMINA_GUI_HOST_H__
