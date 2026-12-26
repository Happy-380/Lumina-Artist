#include "common/gui/lumina_gui.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Must match resources/lumina.rc (IDI 101). Loaded from the host executable
// for both the Lumina-Artist-GUI and Lumina-Artist-Train windows.
#ifndef LUMINA_APP_ICON_ID
#define LUMINA_APP_ICON_ID 101
#endif

namespace lumina::gui {
namespace {

App* g_app = nullptr;

HWND g_hwnd                             = nullptr;
ID3D11Device* g_d3d_device              = nullptr;
ID3D11DeviceContext* g_d3d_context      = nullptr;
IDXGISwapChain* g_swap_chain            = nullptr;
ID3D11RenderTargetView* g_render_target = nullptr;
UINT g_resize_w                         = 0;
UINT g_resize_h                         = 0;

ThemeMode g_theme_mode      = ThemeMode::System;
bool g_theme_dirty          = false;
bool g_font_reload_pending  = false;
float g_dpi_scale           = 1.0f;
int g_requested_tab         = -1;
ImFont* g_about_title_font  = nullptr;

const float kBaseFontSize = 18.0f;

float system_dpi_scale() {
    HDC screen = GetDC(nullptr);
    if (screen == nullptr) return 1.0f;
    const int dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    if (dpi <= 0) return 1.0f;
    return std::max(1.0f, std::min(2.0f, (float) dpi / 96.0f));
}

void initialize_defaults() {
    set_lang(detect_lang());

    ThemeMode mode = ThemeMode::System;
    const char* override_theme = std::getenv("LUMINA_THEME");
    ThemeMode parsed;
    if (override_theme != nullptr && theme_from_code(override_theme, parsed)) {
        mode = parsed;
    }
    g_theme_mode = mode;

    g_requested_tab = -1;
    const char* tab = std::getenv("LUMINA_UI_TAB");
    if (tab != nullptr) {
        g_requested_tab = std::max(0, std::atoi(tab));
    }
}

// Must run before the first window is created, otherwise Windows bitmap-scales
// the whole application on high-DPI monitors and the UI looks blurry.
void enable_dpi_awareness() {
    static bool done = false;
    if (done) return;
    done = true;
    ImGui_ImplWin32_EnableDpiAwareness();
}

void refresh_style() {
    apply_theme(g_theme_mode);
    const float font_size = ImGui::GetFontSize();
    const float scale     = font_size > 0.0f ? font_size / kBaseFontSize : 1.0f;
    if (scale != 1.0f) {
        ImGui::GetStyle().ScaleAllSizes(scale);
    }
}

void load_fonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    io.FontGlobalScale = 1.0f;
    g_about_title_font = nullptr;

    // Round to a whole pixel: fractional font sizes are resampled by ImGui and
    // look soft. The style is scaled by the same ratio in refresh_style().
    const float size = std::floor(kBaseFontSize * g_dpi_scale + 0.5f);

    ImFontConfig config;
    config.OversampleH = 1;
    config.OversampleV = 1;
    config.PixelSnapH  = true;

    ImFont* font = nullptr;
    if (current_lang() == Lang::Chinese) {
        // Full CJK coverage plus arrows / symbols. The "common" range omits
        // characters used by the UI (for example 预 in 预览 or →), which then
        // render as tofu boxes.
        static ImVector<ImWchar> ranges_storage;
        ranges_storage.clear();

        ImFontGlyphRangesBuilder builder;
        builder.AddRanges(io.Fonts->GetGlyphRangesChineseFull());
        static const ImWchar extras[] = {
            0x2000, 0x206F,  // general punctuation
            0x2190, 0x21FF,  // arrows
            0x2500, 0x257F,  // box drawing
            0x25A0, 0x25FF,  // geometric shapes
            0x2600, 0x26FF,  // misc symbols
            0x2700, 0x27BF,  // dingbats
            0,
        };
        builder.AddRanges(extras);

        // Also add every character used by the active translation table.
        const Strings& strings = tr();
        const char* const* fields = reinterpret_cast<const char* const*>(&strings);
        const int field_count     = (int) (sizeof(Strings) / sizeof(const char*));
        for (int i = 0; i < field_count; ++i) {
            if (fields[i] != nullptr) builder.AddText(fields[i]);
        }
        builder.BuildRanges(&ranges_storage);
        const ImWchar* ranges = ranges_storage.Data;

        const char* candidates[] = {
            "C:\\Windows\\Fonts\\msyh.ttc",
            "C:\\Windows\\Fonts\\msyh.ttf",
            "C:\\Windows\\Fonts\\msyhl.ttc",
            "C:\\Windows\\Fonts\\simhei.ttf",
        };
        for (const char* path : candidates) {
            font = io.Fonts->AddFontFromFileTTF(path, size, &config, ranges);
            if (font != nullptr) break;
        }
    } else {
        const char* candidates[] = {
            "C:\\Windows\\Fonts\\segoeui.ttf",
            "C:\\Windows\\Fonts\\arial.ttf",
        };
        for (const char* path : candidates) {
            font = io.Fonts->AddFontFromFileTTF(path, size, &config);
            if (font != nullptr) break;
        }
    }

    if (font == nullptr) {
        font = io.Fonts->AddFontDefault();
        if (font != nullptr && size > 0.0f) {
            io.FontGlobalScale = size / 13.0f;
        }
    }

    // The About page shows the product name in a larger bold face. This font
    // only needs the default Latin ranges; the translated body and version line
    // keep using the regular UI font above.
    const float title_size = std::floor(size * 1.45f + 0.5f);
    const char* title_candidates[] = {
        "C:\\Windows\\Fonts\\segoeuib.ttf",
        "C:\\Windows\\Fonts\\arialbd.ttf",
    };
    for (const char* path : title_candidates) {
        g_about_title_font = io.Fonts->AddFontFromFileTTF(path, title_size, &config);
        if (g_about_title_font != nullptr) break;
    }
    if (g_about_title_font == nullptr) {
        g_about_title_font = font;
    }
}

void update_title_bar_theme(HWND hwnd) {
    if (hwnd == nullptr) return;
    const BOOL dark = is_dark(g_theme_mode) ? TRUE : FALSE;
    // 20 on current Windows, 19 on older builds; ignore failures.
    if (DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)) != S_OK) {
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    }
}

bool create_device_d3d(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount                        = 2;
    sd.BufferDesc.Format                  = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator   = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags                              = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage                        = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow                       = hwnd;
    sd.SampleDesc.Count                   = 1;
    sd.SampleDesc.Quality                 = 0;
    sd.Windowed                           = TRUE;
    sd.SwapEffect                         = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL        level   = D3D_FEATURE_LEVEL_11_0;
    const HRESULT            res     = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION,
        &sd, &g_swap_chain, &g_d3d_device, &level, &g_d3d_context);
    if (res == DXGI_ERROR_UNSUPPORTED) {
        return SUCCEEDED(D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2, D3D11_SDK_VERSION,
            &sd, &g_swap_chain, &g_d3d_device, &level, &g_d3d_context));
    }
    return SUCCEEDED(res);
}

void cleanup_device_d3d() {
    if (g_render_target) { g_render_target->Release(); g_render_target = nullptr; }
    if (g_swap_chain) { g_swap_chain->Release(); g_swap_chain = nullptr; }
    if (g_d3d_context) { g_d3d_context->Release(); g_d3d_context = nullptr; }
    if (g_d3d_device) { g_d3d_device->Release(); g_d3d_device = nullptr; }
}

void create_render_target() {
    if (g_swap_chain == nullptr) return;
    ID3D11Texture2D* back_buffer = nullptr;
    g_swap_chain->GetBuffer(0, IID_PPV_ARGS(&back_buffer));
    if (back_buffer != nullptr) {
        g_d3d_device->CreateRenderTargetView(back_buffer, nullptr, &g_render_target);
        back_buffer->Release();
    }
}

void cleanup_render_target() {
    if (g_render_target) { g_render_target->Release(); g_render_target = nullptr; }
}

LRESULT WINAPI wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_DROPFILES) {
        HDROP drop       = (HDROP) wparam;
        const UINT count = DragQueryFileA(drop, 0xFFFFFFFF, nullptr, 0);
        if (count > 0 && g_app != nullptr && g_app->on_drop) {
            char path[MAX_PATH] = { 0 };
            DragQueryFileA(drop, 0, path, MAX_PATH);
            g_app->on_drop(path);
        }
        DragFinish(drop);
        return 0;
    }
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
        return true;
    }
    switch (msg) {
        case WM_SIZE:
            if (wparam == SIZE_MINIMIZED) return 0;
            g_resize_w = (UINT) LOWORD(lparam);
            g_resize_h = (UINT) HIWORD(lparam);
            return 0;
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
            if (g_theme_mode == ThemeMode::System) {
                g_theme_dirty = true;
            }
            break;
        case WM_SYSCOMMAND:
            if ((wparam & 0xfff0) == SC_KEYMENU) return 0;
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

}  // namespace

// ---------------------------------------------------------------------------
// Public state accessors
// ---------------------------------------------------------------------------

ThemeMode theme_mode() {
    return g_theme_mode;
}

void set_theme_mode(ThemeMode mode) {
    if (g_theme_mode == mode) return;
    g_theme_mode = mode;
    g_theme_dirty = true;
}

void set_ui_lang(Lang lang) {
    if (current_lang() == lang) return;
    set_lang(lang);
    g_font_reload_pending = true;
}

ImFont* about_title_font() {
    return g_about_title_font;
}

void request_close() {
    if (g_hwnd != nullptr) {
        PostMessageA(g_hwnd, WM_CLOSE, 0, 0);
    }
}

int requested_tab() {
    return g_requested_tab;
}

// ---------------------------------------------------------------------------
// Native dialogs
// ---------------------------------------------------------------------------

namespace {

std::wstring utf8_to_wide(const std::string& text) {
    if (text.empty()) return std::wstring();
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int) text.size(), nullptr, 0);
    if (length <= 0) return std::wstring();
    std::wstring wide((size_t) length, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int) text.size(), &wide[0], length);
    return wide;
}

std::string wide_to_utf8(const std::wstring& text) {
    if (text.empty()) return std::string();
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int) text.size(),
                                           nullptr, 0, nullptr, nullptr);
    if (length <= 0) return std::string();
    std::string narrow((size_t) length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int) text.size(), &narrow[0], length,
                        nullptr, nullptr);
    return narrow;
}

// Convert the ANSI double-NUL filter list to the wide equivalent.
std::wstring filter_to_wide(const char* filter) {
    std::wstring out;
    if (filter == nullptr) return out;
    const char* cursor = filter;
    while (*cursor != '\0') {
        const std::string segment(cursor);
        out += utf8_to_wide(segment);
        out.push_back(L'\0');
        cursor += segment.size() + 1;
    }
    out.push_back(L'\0');
    return out;
}

}  // namespace

std::string open_file_dialog(const char* title, const char* filter) {
    if (g_hwnd == nullptr) return std::string();
    const std::wstring wide_title = utf8_to_wide(title != nullptr ? title : "");
    const std::wstring wide_filter = filter_to_wide(filter);

    wchar_t buffer[MAX_PATH] = { 0 };
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hwnd;
    ofn.lpstrFilter = wide_filter.c_str();
    ofn.lpstrTitle  = wide_title.c_str();
    ofn.lpstrFile   = buffer;
    ofn.nMaxFile    = MAX_PATH;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    return GetOpenFileNameW(&ofn) ? wide_to_utf8(buffer) : std::string();
}

std::string save_file_dialog(const char* title, const char* filter, const char* default_ext) {
    if (g_hwnd == nullptr) return std::string();
    const std::wstring wide_title = utf8_to_wide(title != nullptr ? title : "");
    const std::wstring wide_filter = filter_to_wide(filter);
    const std::wstring wide_ext = utf8_to_wide(default_ext != nullptr ? default_ext : "");

    wchar_t buffer[MAX_PATH] = { 0 };
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hwnd;
    ofn.lpstrFilter = wide_filter.c_str();
    ofn.lpstrTitle  = wide_title.c_str();
    ofn.lpstrFile   = buffer;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrDefExt = wide_ext.empty() ? nullptr : wide_ext.c_str();
    ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    return GetSaveFileNameW(&ofn) ? wide_to_utf8(buffer) : std::string();
}

std::string open_folder_dialog(const char* title) {
    if (g_hwnd == nullptr) return std::string();
    const std::wstring wide_title = utf8_to_wide(title != nullptr ? title : "");

    BROWSEINFOW bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = wide_title.c_str();
    bi.ulFlags   = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (idl == nullptr) return std::string();
    wchar_t path[MAX_PATH] = { 0 };
    const bool ok          = SHGetPathFromIDListW(idl, path) != FALSE;
    CoTaskMemFree(idl);
    return ok ? wide_to_utf8(path) : std::string();
}

// ---------------------------------------------------------------------------
// PreviewTexture
// ---------------------------------------------------------------------------

void PreviewTexture::set(int width, int height, const std::vector<uint8_t>& rgba) {
    set(width, height, rgba.empty() ? nullptr : rgba.data(), rgba.size());
}

void PreviewTexture::set(int width, int height, const uint8_t* rgba, size_t bytes) {
    const size_t expected = (size_t) std::max(0, width) * (size_t) std::max(0, height) * 4u;
    if (width <= 0 || height <= 0 || rgba == nullptr || bytes < expected) {
        clear();
        return;
    }

    if (texture_ != nullptr) {
        reinterpret_cast<ID3D11ShaderResourceView*>(texture_)->Release();
        texture_ = nullptr;
    }
    width_  = width;
    height_ = height;

    if (g_d3d_device == nullptr) {
        // Headless self-test: keep the dimensions but skip the GPU upload.
        return;
    }

    D3D11_TEXTURE2D_DESC desc;
    ZeroMemory(&desc, sizeof(desc));
    desc.Width            = (UINT) width;
    desc.Height           = (UINT) height;
    desc.MipLevels        = 1;
    desc.ArraySize        = 1;
    desc.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage            = D3D11_USAGE_DEFAULT;
    desc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA sub;
    ZeroMemory(&sub, sizeof(sub));
    sub.pSysMem     = rgba;
    sub.SysMemPitch = (UINT) width * 4;

    ID3D11Texture2D* texture = nullptr;
    if (SUCCEEDED(g_d3d_device->CreateTexture2D(&desc, &sub, &texture))) {
        ID3D11ShaderResourceView* srv = nullptr;
        g_d3d_device->CreateShaderResourceView(texture, nullptr, &srv);
        texture->Release();
        texture_ = srv;
    }
}

void PreviewTexture::clear() {
    if (texture_ != nullptr) {
        reinterpret_cast<ID3D11ShaderResourceView*>(texture_)->Release();
        texture_ = nullptr;
    }
    width_  = 0;
    height_ = 0;
}

ImTextureID PreviewTexture::texture() const {
    return (ImTextureID) texture_;
}

// ---------------------------------------------------------------------------
// Windowed application
// ---------------------------------------------------------------------------

int run(const App& app) {
    enable_dpi_awareness();
    g_app        = const_cast<App*>(&app);
    g_dpi_scale  = system_dpi_scale();
    initialize_defaults();
    g_requested_tab = -1;

    HINSTANCE instance = GetModuleHandleA(nullptr);

    // Use the embedded application icon for the title bar and taskbar. The
    // resource is present in every Lumina-Artist executable; fall back to the
    // system default if a host without the resource links this library.
    HICON app_icon = static_cast<HICON>(LoadImageA(
        instance, MAKEINTRESOURCEA(LUMINA_APP_ICON_ID), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED));
    HICON app_icon_small = static_cast<HICON>(LoadImageA(
        instance, MAKEINTRESOURCEA(LUMINA_APP_ICON_ID), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));

    WNDCLASSEXA wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_CLASSDC;
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = instance;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon         = app_icon;
    wc.hIconSm       = app_icon_small;
    wc.lpszClassName = app.class_name.c_str();
    RegisterClassExA(&wc);

    RECT work;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    const int screen_w = work.right - work.left;
    const int screen_h = work.bottom - work.top;
    const int win_w    = std::min((int) (app.width * g_dpi_scale), screen_w - 20);
    const int win_h    = std::min((int) (app.height * g_dpi_scale), screen_h - 20);
    const int pos_x    = work.left + (screen_w - win_w) / 2;
    const int pos_y    = work.top + (screen_h - win_h) / 2;

    g_hwnd = CreateWindowA(app.class_name.c_str(), app.title.c_str(), WS_OVERLAPPEDWINDOW,
                           pos_x, pos_y, win_w, win_h, nullptr, nullptr, instance, nullptr);
    if (g_hwnd == nullptr) {
        UnregisterClassA(app.class_name.c_str(), instance);
        return 1;
    }
    if (app_icon != nullptr) {
        SendMessageA(g_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(app_icon));
    }
    if (app_icon_small != nullptr) {
        SendMessageA(g_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(app_icon_small));
    }
    DragAcceptFiles(g_hwnd, TRUE);

    if (!create_device_d3d(g_hwnd)) {
        cleanup_device_d3d();
        DestroyWindow(g_hwnd);
        UnregisterClassA(app.class_name.c_str(), instance);
        MessageBoxA(nullptr, "Failed to create a Direct3D 11 device.", app.title.c_str(), MB_ICONERROR);
        return 1;
    }
    create_render_target();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    load_fonts();
    refresh_style();

    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_d3d_device, g_d3d_context);

    update_title_bar_theme(g_hwnd);
    ShowWindow(g_hwnd, SW_SHOWDEFAULT);
    UpdateWindow(g_hwnd);

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        if (g_theme_dirty) {
            g_theme_dirty = false;
            refresh_style();
            update_title_bar_theme(g_hwnd);
        }

        if (g_font_reload_pending) {
            g_font_reload_pending = false;
            ImGui_ImplDX11_InvalidateDeviceObjects();
            load_fonts();
            ImGui_ImplDX11_CreateDeviceObjects();
        }

        if (g_resize_w != 0 && g_resize_h != 0) {
            cleanup_render_target();
            g_swap_chain->ResizeBuffers(0, g_resize_w, g_resize_h, DXGI_FORMAT_UNKNOWN, 0);
            g_resize_w = g_resize_h = 0;
            create_render_target();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (app.draw) {
            app.draw();
        }
        ImGui::Render();

        const ImVec4 bg = is_dark(g_theme_mode) ? ImVec4(0.078f, 0.086f, 0.106f, 1.0f)
                                                 : ImVec4(0.957f, 0.965f, 0.976f, 1.0f);
        const float clear[4] = { bg.x, bg.y, bg.z, bg.w };
        g_d3d_context->OMSetRenderTargets(1, &g_render_target, nullptr);
        g_d3d_context->ClearRenderTargetView(g_render_target, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap_chain->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanup_device_d3d();
    DestroyWindow(g_hwnd);
    UnregisterClassA(app.class_name.c_str(), instance);
    g_app   = nullptr;
    g_hwnd  = nullptr;
    return 0;
}

// ---------------------------------------------------------------------------
// Headless self test
// ---------------------------------------------------------------------------

// Count codepoints in the active translation table that the loaded font cannot
// render (they would show up as tofu boxes).
int count_missing_glyphs(const ImFont* font) {
    if (font == nullptr) return -1;
    const Strings& strings = tr();
    // Strings is a plain struct of const char* fields.
    const char* const* fields = reinterpret_cast<const char* const*>(&strings);
    const int field_count     = (int) (sizeof(Strings) / sizeof(const char*));
    int missing = 0;
    for (int i = 0; i < field_count; ++i) {
        const unsigned char* p = reinterpret_cast<const unsigned char*>(fields[i]);
        if (p == nullptr) continue;
        while (*p != 0) {
            unsigned int cp = 0;
            int len         = 1;
            if (*p < 0x80) {
                cp = *p;
            } else if ((*p & 0xE0) == 0xC0) {
                cp  = (*p & 0x1F) << 6;
                len = 2;
            } else if ((*p & 0xF0) == 0xE0) {
                cp  = (*p & 0x0F) << 12;
                len = 3;
            } else if ((*p & 0xF8) == 0xF0) {
                cp  = (*p & 0x07) << 18;
                len = 4;
            }
            for (int k = 1; k < len && p[k] != 0; ++k) {
                cp |= (unsigned int) (p[k] & 0x3F) << (6 * (len - 1 - k));
            }
            if (font->FindGlyphNoFallback((ImWchar) cp) == nullptr) ++missing;
            p += len;
        }
    }
    return missing;
}

int run_self_test(App app, int frames, bool verbose) {
    enable_dpi_awareness();
    g_dpi_scale = 1.0f;
    initialize_defaults();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename  = nullptr;
    io.DisplaySize  = ImVec2((float) app.width, (float) app.height);
    io.DeltaTime    = 1.0f / 60.0f;

    load_fonts();
    refresh_style();

    unsigned char* pixels = nullptr;
    int font_w = 0;
    int font_h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &font_w, &font_h);
    io.Fonts->SetTexID((ImTextureID) (intptr_t) 1);

    bool ok = pixels != nullptr && font_w > 0 && font_h > 0;
    const int missing_glyphs = count_missing_glyphs(io.Fonts->Fonts.empty() ? nullptr : io.Fonts->Fonts[0]);
    if (missing_glyphs != 0) ok = false;

    // Round-trip a Chinese string through the wide-char conversion used by the
    // native file dialogs; a mismatch means the dialog titles would be garbled.
    const std::string probe = "\xE9\x80\x89\xE6\x8B\xA9\xE6\xA8\xA1\xE5\x9E\x8B";  // 选择模型
    const bool utf8_ok = wide_to_utf8(utf8_to_wide(probe)) == probe;
    if (!utf8_ok) ok = false;

    int total_vertices = 0;
    int total_cmd_lists = 0;

    for (int frame = 0; frame < frames && ok; ++frame) {
        ImGui::NewFrame();
        if (app.draw) {
            app.draw();
        } else {
            ImGui::Begin("SelfTest", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
            ImGui::TextUnformatted("Lumina GUI self-test");
            ImGui::End();
        }
        ImGui::Render();
        const ImDrawData* draw_data = ImGui::GetDrawData();
        if (draw_data == nullptr) {
            ok = false;
            break;
        }
        total_vertices += draw_data->TotalVtxCount;
        total_cmd_lists += draw_data->CmdListsCount;
    }

    if (ok && total_vertices <= 0) {
        ok = false;
    }

    if (verbose) {
        std::printf("[ui-self-test] lang=%s theme=%s atlas=%dx%d frames=%d vertices=%d cmd_lists=%d missing_glyphs=%d utf8_ok=%d -> %s\n",
                    lang_code(current_lang()), theme_code(g_theme_mode), font_w, font_h,
                    frames, total_vertices, total_cmd_lists, missing_glyphs, utf8_ok ? 1 : 0, ok ? "ok" : "FAILED");
    }

    ImGui::DestroyContext();
    return ok ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Shared widgets
// ---------------------------------------------------------------------------

void draw_about_credits() {
    const Strings& s = tr();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored(accent_color(), "%s", s.maintainer);
    auto about_link = [](const char* label, const char* url) {
        ImGui::PushStyleColor(ImGuiCol_Text, accent_color());
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine(
                ImVec2(min.x, max.y - 1.0f), ImVec2(max.x, max.y - 1.0f),
                ImGui::GetColorU32(accent_color()), 1.0f);
            ImGui::SetTooltip("%s", url);
        }
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
        }
    };

    ImGui::TextDisabled("Happy-380  -");
    ImGui::SameLine(0.0f, 6.0f);
    about_link("github.com/Happy-380", "https://github.com/Happy-380");

    ImGui::TextDisabled("GitHub:");
    ImGui::SameLine(0.0f, 6.0f);
    about_link("github.com/Happy-380/Lumina-Artist",
               "https://github.com/Happy-380/Lumina-Artist");

    ImGui::TextDisabled("%s:", s.support);
    ImGui::SameLine(0.0f, 6.0f);
    about_link("afdian.com/a/lumi_380", "https://afdian.com/a/lumi_380");
    ImGui::TextDisabled("Bilibili:");
    ImGui::SameLine(0.0f, 6.0f);
    about_link("space.bilibili.com/3546376302496335",
               "https://space.bilibili.com/3546376302496335");
    ImGui::TextDisabled("Lumina-Engine:");
    ImGui::SameLine(0.0f, 6.0f);
    about_link("github.com/Happy-380/Lumina-Engine",
               "https://github.com/Happy-380/Lumina-Engine");
    ImGui::TextDisabled("%s:", s.license);
    ImGui::SameLine(0.0f, 6.0f);
    about_link("AGPL-3.0", "https://www.gnu.org/licenses/agpl-3.0.html");
    ImGui::Spacing();
    ImGui::TextColored(accent_color(), "%s", s.third_party);
    ImGui::TextDisabled("Dear ImGui %s - MIT", ImGui::GetVersion());
    ImGui::TextDisabled("Direct3D 11 - Microsoft Windows SDK");
    ImGui::TextDisabled("stable-diffusion.cpp - MIT");
    ImGui::TextDisabled("ggml - MIT");
    ImGui::Spacing();
    about_link("github.com/ocornut/imgui", "https://github.com/ocornut/imgui");
    about_link("github.com/leejet/stable-diffusion.cpp",
               "https://github.com/leejet/stable-diffusion.cpp");
    about_link("github.com/ggml-org/ggml", "https://github.com/ggml-org/ggml");
    ImGui::Spacing();
    ImGui::TextDisabled("%s", s.third_party_note);
}

float ui_scale() {
    const float size = ImGui::GetFontSize();
    return size > 0.0f ? size / 18.0f : 1.0f;
}

bool accent_button(const char* label, const ImVec2& size, bool enabled) {
    const ImVec4 accent = accent_color();
    const ImVec4 hover(std::min(1.0f, accent.x + 0.08f),
                       std::min(1.0f, accent.y + 0.08f),
                       std::min(1.0f, accent.z + 0.08f), 1.0f);
    const ImVec4 active(accent.x * 0.85f, accent.y * 0.85f, accent.z * 0.85f, 1.0f);

    ImGui::PushStyleColor(ImGuiCol_Button, accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, active);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    if (!enabled) ImGui::BeginDisabled();
    const bool clicked = ImGui::Button(label, size);
    if (!enabled) ImGui::EndDisabled();
    ImGui::PopStyleColor(4);
    return clicked;
}

bool path_field(const char* id, char* buffer, size_t size, const char* browse_title,
                const char* filter, bool folder) {
    bool changed = false;
    const float scale  = ui_scale();
    const float button = ImGui::CalcTextSize(tr().browse).x + 24.0f * scale;

    const std::string input_id = std::string("##") + id;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - button - ImGui::GetStyle().ItemSpacing.x);
    changed |= ImGui::InputText(input_id.c_str(), buffer, size);
    ImGui::SameLine();

    const std::string button_id = std::string(tr().browse) + "##" + id;
    if (ImGui::Button(button_id.c_str(), ImVec2(button, 0.0f))) {
        const std::string picked = folder ? open_folder_dialog(browse_title)
                                          : open_file_dialog(browse_title, filter);
        if (!picked.empty()) {
            std::snprintf(buffer, size, "%s", picked.c_str());
            changed = true;
        }
    }
    return changed;
}

// ---------------------------------------------------------------------------
// Sidebar navigation
// ---------------------------------------------------------------------------

namespace {

// All icons are built from ImDrawList primitives so they render identically in
// every language and never depend on a symbol being present in the font atlas.
void draw_nav_icon(ImDrawList* dl, ImVec2 c, float r, ImU32 col, NavIcon icon) {
    const float t = std::max(1.4f, r * 0.22f);
    switch (icon) {
        case NavIcon::Image: {
            dl->AddRect(ImVec2(c.x - r, c.y - r * 0.82f), ImVec2(c.x + r, c.y + r * 0.82f),
                        col, r * 0.28f, 0, t);
            dl->AddCircleFilled(ImVec2(c.x - r * 0.35f, c.y - r * 0.30f), r * 0.20f, col);
            const ImVec2 pts[4] = {
                ImVec2(c.x - r * 0.88f, c.y + r * 0.70f),
                ImVec2(c.x - r * 0.10f, c.y - r * 0.22f),
                ImVec2(c.x + r * 0.34f, c.y + r * 0.20f),
                ImVec2(c.x + r * 0.94f, c.y - r * 0.34f),
            };
            dl->AddPolyline(pts, 4, col, 0, t);
            break;
        }
        case NavIcon::Archive: {
            dl->AddRect(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y - r * 0.34f),
                        col, r * 0.22f, 0, t);
            dl->AddRect(ImVec2(c.x - r * 0.72f, c.y - r * 0.10f), ImVec2(c.x + r * 0.72f, c.y + r),
                        col, r * 0.22f, 0, t);
            dl->AddLine(ImVec2(c.x - r * 0.30f, c.y + r * 0.28f),
                        ImVec2(c.x + r * 0.30f, c.y + r * 0.28f), col, t);
            break;
        }
        case NavIcon::Sparkle: {
            ImVec2 pts[8];
            for (int i = 0; i < 8; ++i) {
                const float angle = -1.5707963f + (float) i * 0.7853982f;
                const float rr    = (i % 2 == 0) ? r * 1.05f : r * 0.40f;
                pts[i] = ImVec2(c.x + std::cos(angle) * rr, c.y + std::sin(angle) * rr);
            }
            dl->AddConvexPolyFilled(pts, 8, col);
            dl->AddCircleFilled(ImVec2(c.x + r * 0.62f, c.y - r * 0.58f), r * 0.17f, col);
            break;
        }
        case NavIcon::Layers: {
            dl->AddRect(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r * 0.38f, c.y + r * 0.38f),
                        col, r * 0.22f, 0, t);
            dl->AddRect(ImVec2(c.x - r * 0.38f, c.y - r * 0.38f), ImVec2(c.x + r, c.y + r),
                        col, r * 0.22f, 0, t);
            break;
        }
        case NavIcon::Sliders: {
            for (int i = 0; i < 3; ++i) {
                const float y = c.y + ((float) i - 1.0f) * r * 0.62f;
                dl->AddLine(ImVec2(c.x - r, y), ImVec2(c.x + r, y), col, t * 0.85f);
                const float kx = c.x + (i == 0 ? -r * 0.28f : (i == 1 ? r * 0.34f : -r * 0.04f));
                dl->AddCircleFilled(ImVec2(kx, y), r * 0.20f, col);
            }
            break;
        }
        case NavIcon::Info: {
            dl->AddCircle(c, r, col, 0, t);
            dl->AddCircleFilled(ImVec2(c.x, c.y - r * 0.42f), r * 0.13f, col);
            dl->AddLine(ImVec2(c.x, c.y - r * 0.06f), ImVec2(c.x, c.y + r * 0.50f), col, t);
            break;
        }
    }
}

}  // namespace

float sidebar_width(bool collapsed) {
    return (collapsed ? 74.0f : 218.0f) * ui_scale();
}

void field_label(const char* text) {
    ImGui::TextDisabled("%s", text != nullptr ? text : "");
}

void set_field_width(float slot_width) {
    const float width = slot_width > 0.0f ? slot_width : ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(std::max(40.0f * ui_scale(), width));
}

float damp(float current, float target, float speed) {
    const float dt = ImGui::GetIO().DeltaTime;
    if (dt <= 0.0f || speed <= 0.0f) {
        return target;
    }
    const float t = 1.0f - std::exp(-speed * dt);
    return current + (target - current) * t;
}

float animate_value(ImGuiID id, float target, float speed, float initial) {
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const float current   = storage->GetFloat(id, initial);
    const float next      = damp(current, target, speed);
    storage->SetFloat(id, next);
    return next;
}

bool collapse_button(bool point_right, float size) {
    const float button = size > 0.0f ? size : ImGui::GetFrameHeight();
    const ImVec2 pos   = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##collapse", ImVec2(button, button));
    const bool hovered = ImGui::IsItemHovered();
    const bool held    = ImGui::IsItemActive();
    const bool clicked = ImGui::IsItemClicked();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + button, pos.y + button);
    const ImU32 bg = held   ? ImGui::GetColorU32(ImGuiCol_HeaderActive)
                     : hovered ? ImGui::GetColorU32(ImGuiCol_HeaderHovered)
                               : ImGui::GetColorU32(ImGuiCol_Header);
    dl->AddRectFilled(pos, max, bg, button * 0.30f);

    const ImU32 col = ImGui::GetColorU32(ImGuiCol_Text);
    const float cx  = pos.x + button * 0.5f;
    const float cy  = pos.y + button * 0.5f;
    const float w   = button * 0.15f;
    const float h   = button * 0.22f;
    const float dir = point_right ? 1.0f : -1.0f;
    const float tip_x = cx + w * dir;
    const float b_x   = cx - w * dir;
    const float t     = std::max(1.6f, button * 0.095f);
    dl->AddLine(ImVec2(b_x, cy - h), ImVec2(tip_x, cy), col, t);
    dl->AddLine(ImVec2(tip_x, cy), ImVec2(b_x, cy + h), col, t);
    return clicked;
}

bool nav_item(const char* label, NavIcon icon, bool selected, bool collapsed) {
    ImGuiStyle& style  = ImGui::GetStyle();
    const float scale  = ui_scale();
    const float height = ImGui::GetFrameHeight() * 1.62f;
    const float width  = ImGui::GetContentRegionAvail().x;

    ImGui::PushID(label);
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID sel_key = ImGui::GetID("##nav_sel");
    const ImGuiID hov_key = ImGui::GetID("##nav_hov");

    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##nav", ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const bool held    = ImGui::IsItemActive();
    const bool clicked = ImGui::IsItemClicked();

    // Frame-rate independent easing keeps the highlight smooth on any FPS and
    // still settles immediately when DeltaTime is unavailable.
    const float sel = damp(storage->GetFloat(sel_key, selected ? 1.0f : 0.0f), selected ? 1.0f : 0.0f, 13.0f);
    const float hov = damp(storage->GetFloat(hov_key, 0.0f), (hovered || held) ? 1.0f : 0.0f, 16.0f);
    storage->SetFloat(sel_key, sel);
    storage->SetFloat(hov_key, hov);

    ImDrawList* dl       = ImGui::GetWindowDrawList();
    const ImVec4 accent  = accent_color();
    const float rounding = 10.0f * scale;
    const ImVec2 row_max(pos.x + width, pos.y + height);

    const float bg_alpha = 0.16f * sel + 0.10f * hov;
    if (bg_alpha > 0.002f) {
        dl->AddRectFilled(pos, row_max, ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, bg_alpha)), rounding);
    }
    if (sel > 0.01f) {
        const float inset = 0.05f * (1.0f - sel);
        dl->AddRectFilled(ImVec2(pos.x + 2.0f * scale, pos.y + height * (0.24f + inset)),
                          ImVec2(pos.x + 5.0f * scale, pos.y + height * (0.76f - inset)),
                          ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, sel)), 2.0f * scale);
    }

    const auto mix = [](const ImVec4& a, const ImVec4& b, float t) {
        return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                      a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
    };
    const ImVec4 text_col = mix(style.Colors[ImGuiCol_Text], accent, sel);
    const ImVec4 icon_col = mix(style.Colors[ImGuiCol_TextDisabled], accent, sel);
    const float icon_box  = height - 12.0f * scale;
    const float icon_cx   = collapsed ? pos.x + width * 0.5f
                                      : pos.x + 10.0f * scale + icon_box * 0.5f;
    const ImVec2 icon_center(icon_cx, pos.y + height * 0.5f);

    const float plate_alpha = (0.09f + 0.09f * sel) * (1.0f + 0.08f * hov);
    dl->AddRectFilled(ImVec2(icon_center.x - icon_box * 0.5f, icon_center.y - icon_box * 0.5f),
                      ImVec2(icon_center.x + icon_box * 0.5f, icon_center.y + icon_box * 0.5f),
                      ImGui::GetColorU32(ImVec4(icon_col.x, icon_col.y, icon_col.z, plate_alpha)),
                      icon_box * 0.30f);
    draw_nav_icon(dl, icon_center, icon_box * 0.28f, ImGui::GetColorU32(icon_col), icon);

    if (!collapsed) {
        const ImVec2 text_pos(pos.x + 10.0f * scale + icon_box + 12.0f * scale,
                              pos.y + (height - ImGui::GetTextLineHeight()) * 0.5f);
        dl->AddText(text_pos, ImGui::GetColorU32(text_col), label);
    } else if (hovered) {
        ImGui::SetTooltip("%s", label);
    }

    ImGui::PopID();
    return clicked;
}

}  // namespace lumina::gui
