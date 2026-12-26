// Decodes the About-page logo from the executable's RCDATA resource.
//
// The logo is a PNG (resources/lumina-about.png) rather than an icon so it can
// be uploaded directly to a D3D11 texture for ImGui. The implementation is
// deliberately separate from media_io.cpp: that file compiles stb_image with
// STB_IMAGE_STATIC, so its symbols are not visible here.

#include "common/gui/lumina_gui.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include "stb_image.h"

namespace lumina::gui {
namespace {

constexpr int kAboutLogoResource = 102;

PreviewTexture g_about_logo;
bool g_about_logo_tried = false;

}  // namespace

ImTextureID about_logo_texture() {
    if (!g_about_logo_tried) {
        g_about_logo_tried = true;

        HINSTANCE instance = GetModuleHandleA(nullptr);
        HRSRC resource = FindResourceA(instance, MAKEINTRESOURCEA(kAboutLogoResource), RT_RCDATA);
        if (resource != nullptr) {
            HGLOBAL handle = LoadResource(instance, resource);
            const void* data = handle != nullptr ? LockResource(handle) : nullptr;
            const DWORD size = SizeofResource(instance, resource);
            if (data != nullptr && size > 0) {
                int width = 0;
                int height = 0;
                int channels = 0;
                stbi_uc* pixels = stbi_load_from_memory(static_cast<const stbi_uc*>(data),
                                                        static_cast<int>(size),
                                                        &width, &height, &channels, 4);
                if (pixels != nullptr) {
                    g_about_logo.set(width, height, pixels,
                                     static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);
                    stbi_image_free(pixels);
                }
            }
        }
    }
    return g_about_logo.texture();
}

}  // namespace lumina::gui
