include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# ---------------------------------------------------------------------------
# Shared Dear ImGui + desktop GUI support (Windows only).
#
# Both `Lumina-Artist-GUI` and `Lumina-Artist-Train` link these targets so the ImGui
# sources, i18n table, theme palette and Win32/DX11 host are compiled once.
# ---------------------------------------------------------------------------
set(LUMINA_IMGUI_DIR "${PROJECT_SOURCE_DIR}/thirdparty/imgui")
set(LUMINA_GUI_AVAILABLE OFF)

if(WIN32 AND EXISTS "${LUMINA_IMGUI_DIR}/imgui.cpp")
    add_library(lumina_imgui STATIC
        ${LUMINA_IMGUI_DIR}/imgui.cpp
        ${LUMINA_IMGUI_DIR}/imgui_draw.cpp
        ${LUMINA_IMGUI_DIR}/imgui_tables.cpp
        ${LUMINA_IMGUI_DIR}/imgui_widgets.cpp
        ${LUMINA_IMGUI_DIR}/backends/imgui_impl_win32.cpp
        ${LUMINA_IMGUI_DIR}/backends/imgui_impl_dx11.cpp
    )
    target_include_directories(lumina_imgui SYSTEM PUBLIC
        "${LUMINA_IMGUI_DIR}"
        "${LUMINA_IMGUI_DIR}/backends"
    )
    target_link_libraries(lumina_imgui PUBLIC d3d11 dxgi d3dcompiler)
    target_compile_features(lumina_imgui PUBLIC cxx_std_17)

    add_library(lumina_gui STATIC
        common/gui/lumina_i18n.cpp
        common/gui/lumina_theme.cpp
        common/gui/lumina_gui.cpp
        common/gui/lumina_about_logo.cpp
    )
    target_include_directories(lumina_gui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(lumina_gui PRIVATE "${PROJECT_SOURCE_DIR}/thirdparty")
    target_link_libraries(lumina_gui PUBLIC lumina_imgui dwmapi shell32 comdlg32 gdi32 user32 ole32)
    target_compile_features(lumina_gui PUBLIC cxx_std_17)
    set(LUMINA_GUI_AVAILABLE ON)
    message(STATUS "Lumina-Artist: Dear ImGui desktop UI enabled")
else()
    message(STATUS "Lumina-Artist: Dear ImGui not found; desktop GUIs disabled")
endif()

add_subdirectory(cli)
add_subdirectory(server)
if(SD_BUILD_TRAINING)
    add_subdirectory(train)
endif()
if(SD_BUILD_DESKTOP)
    if(LUMINA_GUI_AVAILABLE)
        add_subdirectory(desktop)
    else()
        message(WARNING "SD_BUILD_DESKTOP is ON but the Dear ImGui sources are missing; skipping Lumina-Artist")
    endif()
endif()
