# Example

The following example starts `Lumina-Artist-Server` with a standalone diffusion model, VAE, and LLM text encoder:

```
.\Lumina-Artist-Bin\Lumina-Artist-Server.exe --diffusion-model  Lumina-Artist-Bin\models\diffusion_models\z_image_turbo_bf16.safetensors --vae Lumina-Artist-Bin\models\vae\ae.sft  --llm Lumina-Artist-Bin\models\text_encoders\qwen_3_4b.safetensors --diffusion-fa --offload-to-cpu -v --cfg-scale 1.0
```

What this example does:

* `--diffusion-model` selects the standalone diffusion model
* `--vae` selects the VAE decoder
* `--llm` selects the text encoder / language model used by this pipeline
* `--diffusion-fa` enables flash attention in the diffusion model
* `--offload-to-cpu` reduces VRAM pressure by keeping weights in RAM when possible
* `-v` enables verbose logging (equivalent to `--log-level verbose`)
* `--cfg-scale 1.0` sets the default CFG scale for generation

Logging defaults to `info`. Use `--log-level <level>` to select `debug`, `verbose`,
`info`, `warn`, or `error` (from most to least detailed). Each level includes
messages at that level and all less detailed levels. `-v` and `--verbose` are
equivalent to `--log-level verbose`. If repeated, the last logging option wins.

After the server starts successfully:

* the web UI is available at `http://127.0.0.1:35020/`
* the built-in single-file web UI is always available at `http://127.0.0.1:35020/ui`
* the native async API is available under `/sdcpp/v1/...`
* the compatibility APIs are available under `/v1/...` and `/sdapi/v1/...`

If no frontend is built (no `pnpm`) and `--serve-html-path` is not given, `/` also
serves the built-in web UI (`examples/server/webui_index.h`). It reads
`/sdcpp/v1/capabilities` and automatically picks a generation route (SD1.5 /
SDXL / SDXL-Lightning, plus ESRGAN large-canvas) from the loaded model and the
available LoRA/upscaler directories, while keeping an advanced panel and the CLI
available. Selecting SD1.5 / SDXL / SDXL-Lightning also switches the selected
checkpoint to the matching model family; unavailable route entries are disabled.
During generation the page polls the async job and shows the real sample
step/total plus a live preview frame; the same `progress` object is available in
the job JSON even when preview is disabled. The page has a "Model" dropdown populated from
`--models-dir` / `-m` that loads the chosen checkpoint on first use, and the
prompt boxes start empty. The output size row offers fixed pixel presets plus
buttons for the 11 training aspect ratios (`1:1 4:3 3:4 3:2 2:3 16:9 9:16 2:1
1:2 5:4 4:5`), which keep the current pixel area and align edges to 64. The
advanced panel lists the available adapters
("适配器 Adapter / LoRA") with a bilingual purpose note, per-adapter weight, and
a "合并适配器 Merge adapter" tool that calls `POST /sdcpp/v1/merge_lora` to bake adapters into a base
checkpoint. See the Chinese guide `使用指南.md` section 9 for a walkthrough.

If you want to use a different host or port, pass:

```bash
--listen-ip <ip> --listen-port <port>
```

## On-demand model loading

`Lumina-Artist-Server` does not load a model at startup. The `-m` / `--model` argument is
optional and only defines the default checkpoint; a request may select another
one with a `"model"` JSON field (a name from `GET /sdcpp/v1/models`, a relative
path, or an absolute path). The checkpoint is loaded on first use.

`--models-dir <dir>` adds a directory (scanned recursively) to the selectable
model list. When omitted it defaults to the relative `./models` folder next to
the executable (run from `Lumina-Artist-Bin`). `GET /sdcpp/v1/models` lists the
discovered checkpoints.

Resident models are kept in an LRU cache. Before loading a new checkpoint the
server estimates resident weight size against the machine's physical RAM and
unloads the least recently used models until it fits, so a single model is kept
when RAM is tight and several can stay resident when RAM allows.

`GET /sdcpp/v1/capabilities` returns the default/active model in `model` and
`active_model`, and the selectable list in `models`.

# Frontend

## Build with Frontend

The server can optionally build the web frontend and embed it into the binary as `gen_index_html.h`.

### Requirements

Install the following tools:

* **Node.js** ≥ 20
  https://nodejs.org/

* **pnpm** ≥ 10
  Install via npm:

```bash
npm install -g pnpm
```

Verify installation:

```bash
node -v
pnpm -v
```

### Install frontend dependencies

Go to the frontend directory and install dependencies:

```bash
cd examples/server/frontend
pnpm install
```

### Build the server with CMake

Enable the frontend build option when configuring CMake:

```bash
cmake -B build -DSD_SERVER_BUILD_FRONTEND=ON
cmake --build build --config Release
```

If `pnpm` is available, the build system will automatically run:

```
pnpm run build
pnpm run build:header
```

and embed the generated frontend into the server binary.

## Frontend Repository

The web frontend is maintained in a **separate repository**, https://github.com/leejet/sdcpp-webui.

If you want to modify the UI or frontend logic, please submit pull requests to the **frontend repository**.

This repository (`stable-diffusion.cpp`) only vendors the frontend periodically. Changes from the frontend repo are synchronized:

* approximately **every 1–2 weeks**, or
* when there are **major frontend updates**

Because of this, frontend changes will **not appear here immediately** after being merged upstream.

## Using an external frontend

By default, the server uses the **embedded frontend** generated during the build (`gen_index_html.h`).

You can also serve a custom frontend file instead of the embedded one by using:

```bash
--serve-html-path <path-to-index.html>
```

For example:

```bash
Lumina-Artist-Server --serve-html-path ./index.html
```

In this case, the server will load and serve the specified `index.html` file instead of the embedded frontend. This is useful when:

* developing or testing frontend changes
* using a custom UI
* avoiding rebuilding the binary after frontend modifications

# Usage

For detailed command-line arguments, run:

```bash
./Lumina-Artist-Bin/Lumina-Artist-Server -h
```

For completely black or white images or videos, NaNs, and the `--linear-scale` /
`--attn-scale` startup options, see [Troubleshooting](../../wikis/troubleshooting.md).
