## LoRA

- You can specify the directory where the lora weights are stored via `--lora-model-dir`. If not specified, the default is `./models` (next to the executable when launched from `Lumina-Artist-Bin`).

- LoRA is specified via prompt, just like [stable-diffusion-webui](https://github.com/AUTOMATIC1111/stable-diffusion-webui/wiki/Features#lora).

Here's a simple example:

```
./Lumina-Artist-Bin/Lumina-Artist-Cli -m Lumina-Artist-Bin/models/v1-5-pruned-emaonly.safetensors -p "a lovely cat<lora:marblesh:1>" --lora-model-dir Lumina-Artist-Bin/models
```

`Lumina-Artist-Bin/models/marblesh.safetensors` or `Lumina-Artist-Bin/models/marblesh.ckpt` will be applied to the model

## Selecting adapters (LoRA)

Adapters can be stacked on top of a base model from every interface. This lets
you keep one base checkpoint and a set of small adapters instead of several
multi-GB fine-tunes.

| Interface | How to select adapters |
|---|---|
| `Lumina-Artist-Cli` | `--adapter <path>[:<weight>]`, repeatable; or the `<lora:name:weight>` prompt tag with `--lora-model-dir` |
| `Lumina-Artist-GUI` console | `--adapter <path>[:<weight>]`, repeatable, on `generate` |
| Desktop GUI | the **Adapters (LoRA)** card: add from the model folder or browse, each with weight / enable |
| WebUI | the **适配器 Adapter / LoRA** list in the advanced panel (multi-select + weight) |

```sh
# stack a realism adapter and an LCM few-step adapter on the original SD1.5 base
Lumina-Artist-Cli --mode img_gen -m Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina \
    -p "portrait of a woman, detailed skin" \
    --adapter Lumina-Artist-Bin/models/realism-photo-lora.safetensors.lumina:0.8 \
    --adapter Lumina-Artist-Bin/models/accel-lcm-sd15-lora.safetensors.lumina:1.0 --sampling-method lcm --steps 4 --cfg 1
```

## Bundled SD1.5 adapters (`Lumina-Artist-Bin/models/`, level-9 `.lumina`)

| Adapter | Style / use | Trigger words |
|---|---|---|
| `realism-photo-lora` | realism (can replace a full realism checkpoint) | — |
| `realistic-vision-lora` | realism distilled from Realistic Vision | — |
| `anime-ghibli-lora` | Ghibli / anime | `Studio Ghibli, StdGBRedmAF` |
| `style-pixel-art-lora` | pixel art | `Pixel Art` |
| `style-coloring-book-lora` | coloring book / line art | `ColoringBookAF` |
| `style-3d-render-lora` | 3D render | `3D Render Style, 3DRenderAF` |
| `style-storybook-lora` | children's storybook | `KidsRedmAF` |
| `style-cute-cartoon-lora` | cute cartoon | `CuteCartoonAF` |
| `style-watercolor-lora` | watercolor | — |
| `style-sketch-lora` | sketch / line drawing | — |
| `anime-shinkai-lora` | Makoto Shinkai anime | `shinkai style` |
| `anime-ghibli-iv-lora` | Ghibli (IV) | `ghibli` |
| `style-monet-oil-lora` | Monet / impressionist oil | `monet style` |
| `style-cubism-lora` | cubism | `cubism art` |
| `style-illustration-lora` | illustration | `illustration` |
| `style-retro-cgi-lora` | retro CGI | `retro CGI` |
| `style-cyberpunk-lora` | cyberpunk | `cyberpunk` |
| `style-illusion-lora` | illusion / pattern diffusion | `illusion diffusion` |
| `accel-lcm-sd15-lora` | LCM few-step (`--steps 4 --cfg 1 --sampling-method lcm`) | — |
| `accel-hyper-4step-lora` / `accel-hyper-8step-lora` | Hyper-SD few-step | — |

Plus the SDXL `accel-lightning-sdxl-4step-lora` / `accel-lightning-sdxl-8step-lora`. Sources and
hashes are in `Lumina-Artist-Bin/models/lumina_manifest.txt`. Style adapters stack with the
realism and few-step adapters (adjust the weights).

## Prompt templates / auto-fill

`Lumina-Artist-Bin/models/adapters.txt` holds optional per-adapter metadata
(`name<TAB>trigger<TAB>steps<TAB>cfg<TAB>sampler<TAB>note`; empty fields are
ignored). When an adapter is selected, the desktop GUI and the WebUI
**automatically apply** it: the trigger words are prepended to the positive
prompt once, and acceleration adapters also set their recommended steps / CFG /
sampler. In the desktop GUI each slot also has an **Apply template** button; in
the WebUI hovering an adapter shows its trigger words. Both GUI and WebUI show
the bilingual `note` after the adapter name so users can see what each adapter
does. Edit or extend the file to add your own adapters.

## Merging an adapter into the base

`Lumina-Artist-Train merge` (and `Lumina-Artist-GUI merge`, and
`POST /sdcpp/v1/merge_lora` on the server, and the **合并适配器** panel in the
WebUI) bake adapters into a base checkpoint and write a standalone model. The
training command can also do it right after a run with `--merge`; see
`wikis/training.md`.

```sh
# a `.gguf` base defaults to a `.gguf` output; add `--type f16` to force safetensors
Lumina-Artist-Train merge --model Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina \
    --adapter Lumina-Artist-Bin/models/realism-photo-lora.safetensors.lumina:0.8 \
    --output Lumina-Artist-Bin/models/sd15_realism.gguf --compress
```

# Lora Apply Mode

There are two ways to apply LoRA: **immediately** and **at_runtime**. You can specify it using the `--lora-apply-mode` parameter.

By default, the mode is selected automatically:

* If the model weights contain any quantized parameters, the **at_runtime** mode is used;
* Otherwise, the **immediately** mode is used.

The **immediately** mode may have precision and compatibility issues with quantized parameters, but it usually offers faster inference speed and, in some cases, lower memory usage.
In contrast, the **at_runtime** mode provides better compatibility and higher precision, but inference may be slower and memory usage may be higher in some cases.

