# Lumina-Artist desktop applications

Lumina-Artist ships two Windows desktop front ends built with
[Dear ImGui](https://github.com/ocornut/imgui) and Direct3D 11. Both share the
same back end as the CLI and the WebUI, plus a common language/theme/host
module under `examples/common/gui/`.

| Executable | Sidebar sections | Purpose |
|---|---|---|
| `Lumina-Artist-GUI.exe` | Generate · Compress · About | Text-to-image inference and lossless `.lumina` compression |
| `Lumina-Artist-Train.exe`  | Train · Dataset · Config · About | LoRA training, dataset inspection and config round-tripping |

Each binary is a console-subsystem executable: with **no arguments** the GUI
starts (the console window is hidden), and with **arguments** the same binary
runs as a console CLI. Run `Lumina-Artist-GUI --help` / `Lumina-Artist-Train --help` for
the CLI details.

## Layout

Both apps use the same three-column layout:

1. **Navigation sidebar** (left, collapsible) — brand row with a single-chevron
   (`‹` / `›`) toggle, one vector-icon entry per section, and the language /
   theme selectors pinned to the bottom. When collapsed it shrinks to an icon
   rail and the section names become tooltips.
2. **Parameter column** (middle, scrollable) — the settings cards for the active
   section.
3. **Result column** (right) — `Lumina-Artist` shows the generated image;
   `Lumina-Artist-Train` shows the live progress bar, step/loss/speed table and loss
   curve.

The sidebar icons are drawn with `ImDrawList` primitives instead of a symbol
font, so they render identically in every language and never fall back to tofu
boxes. The layout is exercised headlessly by `--self-test` (see below).

### Animations

A few subtle, frame-rate-independent animations (exponential smoothing on
`DeltaTime`, via `lumina::gui::damp`) keep the UI feeling responsive without
adding clutter:

* navigation rows ease between their normal / hover / selected colors, and the
  selected highlight is animated;
* the sidebar width animates when collapsing or expanding;
* the section body fades in when a different sidebar entry is selected;
* a freshly generated image fades into the preview panel.

The smoothing speeds are deliberately slow-ish so section switches never read as
a bright flash. They are cosmetic only: no window is required and the headless
`--self-test` still renders and validates the same layout.

## Language

The UI follows the Windows UI language at startup: English everywhere except on
Chinese (`zh-*`) systems, where it switches to Simplified Chinese. English is
the default. The sidebar has a language selector and the startup choice can be
overridden with the `LUMINA_LANG` environment variable (`en` or `zh`).

All labels live in one typed table (`lumina_i18n.h`) so a missing translation is
a compile error rather than a blank string.

## Light / dark theme and accent color

The color scheme follows the Windows *app mode* setting by default (read from
`HKCU\...\Themes\Personalize\AppsUseLightTheme`) and reacts live to
`WM_SETTINGCHANGE` / `WM_THEMECHANGED`, including the native title bar. The
sidebar has a three-way selector — **System / Light / Dark** — and the startup
choice can be overridden with `LUMINA_THEME` (`system`, `light`, `dark`).

The **accent color follows the Windows accent color** (`DwmGetColorizationColor`)
for both palettes. Very dark tones are lightened for the dark palette and very
light tones are darkened for the light palette so button text stays readable.
When the system accent is unavailable the apps fall back to a built-in blue.

## Model loading strategy

The apps never load a model at startup. `Lumina-Artist` loads the model lazily
for the requested operation and releases it afterwards; `Lumina-Artist-Train` loads the
base UNet when training starts. Use **Browse...** to point at a `.gguf`,
`.safetensors`, `.lumina` or legacy checkpoint; the model is also picked from
the model folder. The GUI changes its working directory to the executable
folder and looks in the relative `./models` folder there (now
`Lumina-Artist-Bin/models`). It can be overridden in **Model folder** or through
`LUMINA_MODELS_DIR`. `.lumina` containers are detected by magic and
decompressed transparently.

Drag a model file onto either window to select it, a folder onto
`Lumina-Artist-Train` to choose the dataset, or a `.ini` training config to load it.
Training checkpoints are written to the configured output folder and the last
loss curve is plotted live in the Train section.

The default dataset folder is `D:\A-Dataset`.

## Generation routes and resolution strategy

`Lumina-Artist` mirrors the WebUI route presets so the same model/resolution
strategy is applied from the desktop UI:

| Route | Steps | CFG | Sampler | Native |
|---|---|---|---|---|
| SD1.5 | 24 | 7.0 | dpm++2m | 512 |
| SDXL | 25 | 7.0 | dpm++2m | 1024 |
| SDXL + Lightning | 4 | 1.0 | euler | 1024 |

* **Auto** (default) keeps the currently selected model and picks the route from
  its file name (contains `xl` / `sdxl`) and whether an SDXL Lightning LoRA is present.
* Choosing an explicit **SD1.5 / SDXL / SDXL + Lightning** route also switches the
  base checkpoint to the matching model family when one is available in
  `./models` (SD1.5 → non-XL, SDXL/Lightning → XL). Route entries are disabled
  when no matching model exists; Lightning also requires a detected Lightning LoRA.
  The SDXL base route explicitly disables auto-Lightning, while the Lightning
  route enables it. Manually choosing a model whose family does not match the
  current explicit route falls back to **Auto**.
* Choosing a route fills in steps / CFG / sampler and the native size; **Custom**
  leaves the user's values untouched.
* The **strategy** panel shows what will happen for the current resolution:
  * direct generation at the requested size (aligned to a multiple of 64), or
  * the **large-canvas** path: generate at the model's native resolution,
    upscale with ESRGAN (auto-detected `RealESRGAN_x4plus`, configurable), then
    resize to the requested size. This is enabled automatically when the target
    is larger than the native size and an upscaler is available; otherwise a
    tiling-artifact warning is shown.
* The **Resolution** card offers both fixed pixel presets (512², 768², 1024²,
  1024×576, 1920×1080) and the 11 **aspect-ratio presets** used by training
  bucketing (`1:1 4:3 3:4 3:2 2:3 16:9 9:16 2:1 1:2 5:4 4:5`). Clicking a ratio
  keeps the current pixel area and reshapes the canvas (edges rounded to 64),
  e.g. 512² → 704×384 for `16:9`, so the image stays within the model's
  comfortable pixel budget while changing the framing.

The SDXL Lightning LoRA and upscaler paths are auto-detected from the models
folder and can be overridden in the route card. Lightning adapters are only
auto-applied to SDXL checkpoints; an SD1.5 checkpoint keeps the normal SD1.5
route even when an SDXL Lightning file is present, and incompatible adapter
tensors are skipped by the engine instead of aborting the process.

## Adapters (LoRA)

The **Adapters (LoRA)** card stacks any number of LoRA / LoCYRIS adapters on top
of the base model, each with its own enable toggle and weight slider. Adapters
found in the model folder are offered in an add-dropdown, or use **Add adapter**
to type a path (or drop a file onto the window). Each entry shows a bilingual
purpose note from `Lumina-Artist-Bin/models/adapters.txt` (for example
`写实照片 / Photo` or `水彩 / Watercolor`) so users can tell what an adapter
does before selecting it. This makes it practical to keep one small base
checkpoint plus several adapters instead of several multi-GB fine-tunes. The same feature is available as `--adapter <path>[:weight]` on the
CLI and as the `lora` array in the WebUI; see `wikis/lora.md`.

## Generation progress

`Lumina-Artist-GUI` now installs an `sd_set_progress_callback` while a generation
task runs. The progress bar under the Generate button and the bottom status bar
show the current model-loading / sampling step as a percentage (for example
`18/24 · 75%`). The callback is cleared by an RAII guard when the task ends.

The WebUI uses the async job `progress` object (`step`, `total_steps`,
`percent`) for its progress bar and shows the latest preview frame while the
job is generating. Polling still uses `GET /sdcpp/v1/jobs/{id}`.

## Image-to-image (img2img)

The **Image-to-image (img2img)** card on the Generate page takes an optional
**Init image**, a **Strength** slider (0–1; lower keeps the init image, higher
changes more) and an optional **Mask** for local repainting. With an init image
set, generation starts from it instead of pure noise; the engine resizes it to
the requested resolution. The WebUI exposes the same feature (see
`wikis/lora.md` / the server docs). The CLI equivalent is
`-i/--init-img` plus `--strength` and `--mask`, and the HTTP API accepts
`init_image` / `mask_image` / `strength` on `POST /sdcpp/v1/img_gen` as well as
A1111's `POST /sdapi/v1/img2img`.

## Model folder auto-refresh

Both apps re-scan the model folder roughly every 1.5 seconds, so copying a new
checkpoint or adapter into it appears in the dropdown without a manual refresh.
The scan pauses while the dropdown is open so the list never jumps under the
cursor. Parameter cards use two-column tables, so paired inputs (steps / CFG,
width / height, …) stay aligned.

## Font rendering

The window is declared per-monitor DPI aware, fonts are rasterized at a whole
pixel size for the active DPI and pixel-snapped, and the CJK glyph set is built
from the full Unicode range plus arrows/symbols. This keeps the UI crisp on
high-DPI displays and avoids missing glyphs (tofu boxes).

## Example config round trip

```sh
Lumina-Artist-Train config-export my.ini --model D:\models\sd15.safetensors --dataset D:\A-Dataset \
    --precision int8 --threads 6 --save-every 250
Lumina-Artist-Train train --config my.ini
Lumina-Artist-GUI generate --model D:\models\sd15.safetensors --prompt "a photo of sks style"
```

## Build

The desktop apps are built on Windows when `SD_BUILD_DESKTOP` is `ON` (the
default) and the Dear ImGui sources are present in `thirdparty/imgui`. The
`lumina_gui` / `lumina_imgui` helper targets compile ImGui and the shared host
once for both executables.

```sh
cmake -S . -B build -DSD_BUILD_DESKTOP=ON
cmake --build build --target sd-desktop sd-train sd-cli sd-server
```

All executables are written to the repository-level `Lumina-Artist-Bin/`
folder: `Lumina-Artist-GUI.exe`, `Lumina-Artist-Train.exe`, `Lumina-Artist-Cli.exe` and
`Lumina-Artist-Server.exe`. (The CMake target names stay `sd-desktop`, `sd-train`,
`sd-cli`, `sd-server`; only the output folder and file names use the
`Lumina-Artist-` prefix.) Models now live in `Lumina-Artist-Bin/models/`; run the
apps from `Lumina-Artist-Bin` so the default relative `./models` path resolves.
The GUI switches to its executable folder automatically; CLI/Server use the
current working directory.

## Headless UI testing

Both GUI apps accept `--self-test`, which initializes the language, theme, fonts,
widgets and full window layout **without creating a window or a GPU device**,
then renders a few frames in memory and reports the result:

```sh
Lumina-Artist-GUI --self-test
Lumina-Artist-Train  --self-test
```

Useful environment variables for automated checks:

| Variable | Meaning |
|---|---|
| `LUMINA_LANG` | `en` / `zh` — force the UI language |
| `LUMINA_THEME` | `system` / `light` / `dark` — force the palette |
| `LUMINA_UI_TAB` | Section index to select, to exercise non-default sections |
| `LUMINA_MODELS_DIR` | Override the auto-discovered models folder |
| `LUMINA_MODEL` | Force a model path for route detection (self-test only) |

A passing run prints `missing_glyphs=0 utf8_ok=1 -> ok` and exits with code 0.

## Backend threading

Inference and training run on a worker thread so the interface stays responsive;
progress is posted back to the UI thread. `Lumina-Artist` can cancel a running
generation through `sd_cancel_generation`, and `Lumina-Artist-Train` cancels through the
training callback. The generated image is uploaded straight into a Direct3D 11
texture for the preview.
