# Application icon

`lumina.ico` is generated from `logo/3.png`:

- cropped to the badge (the "豆包 AI 生成" watermark is excluded),
- the outer white background is keyed out (the enclosed white ring stays),
- sizes 16/20/24/32/40/48/64/128/256, RGBA, edge-color bleed on transparent pixels.

`lumina.rc.in` embeds it as resource id **101** in the four executables. `lumina-about.png`
is a 256×256 PNG embedded as RCDATA id **102** and decoded for the GUI About page.
The top-level CMake configure step writes the absolute icon path into
`${CMAKE_BINARY_DIR}/lumina.rc`, and `lumina_add_app_icon()` adds it to each
target. `examples/common/gui/lumina_gui.cpp` loads the same id for the
window/taskbar icon.
To replace the icon, overwrite `lumina.ico` (or regenerate it) and rebuild.
