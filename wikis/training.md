# LoRA training (`Lumina-Artist-Train`)

Lumina-Artist adds an in-process C++ LoRA trainer for the UNet diffusion models
already supported for inference (SD1.x, SD2.x and SDXL). No Python or external
training framework is required.

## Pipeline

Training is split into two steps so the frozen VAE and text encoder are only
resident once:

1. **Preprocess** – encode every image to a VAE latent and every caption to text
   conditioning, caching both next to the image.
2. **Train** – load only the UNet, inject trainable LoRA tensors, and run a
   reverse-mode autodiff loop.

```sh
# 1. build the latent / text cache
Lumina-Artist-Train preprocess --model Lumina-Artist-Bin/models/sd15.safetensors.lumina --dataset D:\A-Dataset --resolution 512

# 2. train a LoRA
Lumina-Artist-Train train --model Lumina-Artist-Bin/models/sd15.safetensors.lumina --dataset D:\A-Dataset \
    --output out --precision fp16 --rank 16 --alpha 16 --lr 1e-4 --steps 2000 --threads 12
```

The same `train` command is available from the unified desktop binary
(`Lumina-Artist-GUI train ...`) and from the `Lumina-Artist-Train` console. Running
`Lumina-Artist-Train` with no arguments opens its desktop GUI (Train / Dataset /
Config / About sections) instead; see `wikis/desktop.md`. The GUI follows the
system language and light/dark mode, and can be rendered headlessly for testing
with `Lumina-Artist-Train --self-test`.

For a hands-on walkthrough of building a style + character dataset and setting
every training parameter (including the GUI fields), see
[`wikis/training_dataset_gui.md`](training_dataset_gui.md).

## Configuration files

Every training parameter can be stored in a simple `key = value` file so a run
can be reproduced or launched from the desktop UI:

```ini
model_path = D:\models\sd15.safetensors
vae_path =
dataset_dir = D:\A-Dataset
output_dir = D:\out
output_name = lumina_lora
resolution = 512
enable_bucketing = true
bucket_step = 64
caption_extension = .txt
precision = fp16
lora_rank = 16
lora_alpha = 16
target_modules = to_q,to_k,to_v,to_out.0,proj_in,proj_out
# High-resolution training aids (0 disables each); see the section below.
offset_noise = 0.0
min_snr_gamma = 0.0
batch_size = 1
gradient_accumulation = 1
max_steps = 2000
learning_rate = 1e-4
weight_decay = 0.01
adam_beta1 = 0.9
adam_beta2 = 0.999
adam_eps = 1e-8
warmup_steps = 100
max_grad_norm = 1.0
seed = 42
num_threads = 0
shuffle = true
save_every_steps = 500
log_every_steps = 10
compress_checkpoint = true
lumina_level = 6
# lumina_level is the miniz/deflate level used for the compressed `.lumina`
# checkpoint copy; valid range 1-9 (the writer clamps larger values to 9).
export_adapter = true
merge_with_base = false
merged_output_name = lumina_merged
```

```sh
# create and reuse a config
Lumina-Artist-Train config-export my.ini --model D:\models\sd15.safetensors --dataset D:\A-Dataset \
    --precision int8 --threads 6 --save-every 250
Lumina-Artist-Train train --config my.ini

# the unified desktop binary understands the same commands
Lumina-Artist-GUI train --config my.ini
```

Training flags for the export options: `--export-adapter`,
`--no-export-adapter`, `--merge` (alias `--merge-with-base`) and
`--merged-name <name>`. `Lumina-Artist-Train config-import` prints the resolved
values.

The high-resolution flags are `--offset-noise <f>`, `--min-snr-gamma <f>` and
the `--highres-fix` preset (which sets `offset_noise = 0.1` and
`min_snr_gamma = 5.0` unless they are given explicitly). The old spelling
`noise_offset` is also accepted in config files.

Command-line options override values from `--config`. `num_threads = 0` uses all
logical cores. `save_every_steps = 0` disables intermediate checkpoints (a final
checkpoint is always written).

## Dataset layout

`--dataset` is scanned recursively. Any of `.png/.jpg/.jpeg/.webp/.bmp` is
accepted. A caption is read from:

* the same file name with `--caption-ext` (default `.txt`), or
* a `.json` sidecar with a `caption`, `prompt` or `text` field.

### Aspect-ratio bucketing (`enable_bucketing`)

The dataset may freely mix image sizes and aspect ratios. With bucketing on
(the default) each sample is snapped to the **nearest** of 11 supported ratios
and resized to that ratio at the requested area, so training preserves the
layout instead of distorting it:

| ratio | notes | ratio | notes |
|---|---|---|---|
| `1:1` | square | `16:9` | wide |
| `4:3` | classic photo | `9:16` | tall video |
| `3:4` | portrait photo | `2:1` | panoramic |
| `3:2` | DSLR landscape | `1:2` | very tall |
| `2:3` | DSLR portrait | `5:4` / `4:5` | print |

* The requested `--resolution` is a **target area** (`resolution²`), not a fixed
  edge: the bucketed edge is `resolution` reshaped to the ratio, then floored to
  `--step` (default 64). Example for `--resolution 1024`: `1:1` → 1024×1024,
  `3:2` → 1216×768, `16:9` → 1344×768, `2:1` → 1408×704.
* Images are **centre-cropped** to the bucket ratio first, then resized (not
  stretched). An unusual ratio (e.g. 3:1) snaps to the closest supported one and
  the excess is cropped away.
* The bucketed resolution is stored per sample in the `.latent` cache, and the
  trainer builds each step at that sample's own shape, so a mixed dataset trains
  without padding or resizing.

Pass `--no-bucketing` (or clear the GUI **Aspect-ratio bucketing** checkbox) to
force every sample onto a single square `resolution x resolution` canvas
(centre-cropped). This is useful when you want a strictly square model / cache.
Bucketing only affects the **preprocess** step; change `--resolution` or
`--step` (or the flag) and re-run `preprocess`.

## Cache format

For every image `<name>.png` the preprocessor writes:

* `<name>.latent` – `LAT1` magic, `int32 shape[3]`, then F32 latent data
  (ggml order, i.e. `shape[0]` is the most contiguous dimension).
* `<name>.cond` – `CON1` magic, `int32 shape[2]`, then F32 text conditioning.

Both are little-endian. They can be regenerated at any time.

## Precision

`--precision` is stored in the configuration and round-tripped through config
files. **In this build it does not convert the frozen base weights**: the trainer
uses the weights exactly as they are stored in `--model`.

**Quantized base models are supported.** When a LoRA-targeted weight is stored in
a block-quantized format (Q8_0 / Q4_0 `.gguf`), the trainer keeps it on the normal
inference `ggml_mul_mat` path and adds the low-rank branch as a separate term:

```
y = W_q . x  +  (alpha / rank) * B . (A . x)
```

This avoids materializing a dequantized F32 copy of `W_q`, which the autograd
graph cannot handle reliably for block-quantized types. The quantized weight is
only ever used as the frozen `src0` of a `ggml_mul_mat` (its backward uses
`ggml_out_prod`, which supports quantized `src0`); gradients flow through the
F32 LoRA branch and the activations only.

The trainable LoRA tensors and the backward activations are always F32 so the
optimizer stays numerically well behaved. Keep `--precision fp16` (the flag is
currently inert until base-weight conversion is wired up).

## High-resolution fine-tuning (SD1.x)

SD1.x only ever saw 512px during pretraining, so sampling it above its native
resolution tends to collapse the large-scale structure (repeated/duplicated
objects, flat or over-contrasted backgrounds) long before the VAE or sampler
become the bottleneck. The trainer ships the two training-side techniques that
specifically address this, and they are all that is needed for a LoRA that
behaves at 768 / 1024:

* **`offset_noise` (`--offset-noise`, default `0.0`)** – adds a per-channel
  constant offset `N(0, 1)` to the training noise (Nichol & Dhariwal,
  *Improved Denoising Diffusion Probabilistic Models*). The model must then
  predict noise that carries a low-frequency DC component, which forces it to
  learn global structure and contrast instead of only high-frequency detail.
  This is the single most effective fix for high-resolution SD1.x generation.
  Recommended: `0.1`.
* **`min_snr_gamma` (`--min-snr-gamma`, default `0.0`)** – weights the
  per-timestep loss by `min(SNR_t, gamma) / SNR_t` (Hang et al., *Efficient
  Diffusion Training via Min-SNR Weighting Strategy*). It stops the very noisy
  timesteps from dominating the gradient, which stabilizes fine-tuning at higher
  resolutions. Recommended: `5.0`.

`--highres-fix` is a convenience preset that enables both (`0.1` / `5.0`)
unless the individual flags are also given. The trainer logs the active values
and the per-step `snr_w` so a run can be audited.

Both aids only change what the LoRA learns; inference is untouched, so a LoRA
trained this way loads and merges exactly like any other adapter.

```sh
# high-resolution SD1.5 LoRA: preprocess at the target resolution, then train
Lumina-Artist-Train preprocess --model Lumina-Artist-Bin/models/sd15.safetensors.lumina --dataset D:\A-Dataset \
    --resolution 768 --step 64
Lumina-Artist-Train train --model Lumina-Artist-Bin/models/sd15.safetensors.lumina --dataset D:\A-Dataset \
    --output out --resolution 768 --rank 32 --alpha 32 --lr 1e-4 --steps 4000 \
    --highres-fix --threads 12
```

Notes:

* Preprocess and train **must use the same resolution** (the latent size is
  baked into the cache). Re-run `preprocess` after changing it.
* Training above 512 is markedly heavier: activations (and attention) grow with
  the square of the latent edge. On a CPU-only build prefer 768 over 1024 and
  watch free RAM; the bundled LoRA/conv targets plus `batch_size = 1` keep the
  peak manageable.
* `offset_noise` / `min_snr_gamma` are disabled when set to `0`, and invalid
  (negative / NaN) values are logged and ignored rather than aborting a run.
* The trained adapter is the *training-side* half of the fix. Pair it with the
  inference-side high-res pass (hires-fix / ESRGAN, see `wikis/sd.md` and
  `使用指南.md` §3.3–3.4) for the best 1024+ results.

## Output and export options

The trainer writes a standard LoRA `.safetensors` file with
`lora_<weight>.lora_down` / `lora_up` / `alpha` entries. When
`--no-compress` is not given, a lossless `.lumina` copy is produced as well and
can be loaded directly by the regular inference tools.

Two export options control what is kept after a run:

| Flag / config key | Default | Effect |
|---|---|---|
| `--export-adapter` / `--no-export-adapter`, `export_adapter` | `true` | Keep the standalone LoRA adapter file(s). |
| `--merge` (`--merge-with-base`), `merge_with_base` | `false` | Additionally bake the adapter into the frozen base and write a standalone model. |
| `--merged-name <name>`, `merged_output_name` | `lumina_merged` | File name of the merged model (`.safetensors` is appended if missing). |

With `--no-export-adapter --merge`, only the merged model is kept; the adapter
is deleted after a successful merge (it is kept if the merge fails so the run is
not wasted). Intermediate `_stepN` checkpoints are always kept for safety.

```sh
# single-run export: train, then merge into the base model
Lumina-Artist-Train train --model Lumina-Artist-Bin/models/sd15.safetensors.lumina --dataset D:\A-Dataset \
    --output out --steps 2000 --merge --merged-name sks_style
```

### Merging an existing adapter

`Lumina-Artist-Train merge` bakes any number of adapters into a base checkpoint without
retraining. It reuses the regular convert pipeline, so the LoRA is applied for
the current model family and a standalone model is written:

```sh
Lumina-Artist-Train merge --model Lumina-Artist-Bin/models/sd15.safetensors.lumina \
    --adapter Lumina-Artist-Bin/models/realism-photo-lora.safetensors.lumina:0.8 \
    --adapter Lumina-Artist-Bin/models/accel-lcm-sd15-lora.safetensors.lumina:1.0 \
    --output out/sd15_realism_lcm.safetensors --compress
```

The unified desktop binary exposes the same command as `Lumina-Artist-GUI merge`,
and the WebUI exposes it as `POST /sdcpp/v1/merge_lora`.

Output format: when `--output` has no extension and the base is a `.gguf`, the
merged model is written as `.gguf` (block-quantized weights are not a safetensors
dtype); otherwise `.safetensors`. To force a dequantized safetensors output from
a quantized base, pass `--type f16`. `--compress` also writes a `.lumina` copy.

## Backward-pass support

The training graph uses ggml's autograd. Besides the layer/group normalization
and concatenate/upsample backward implementations (`GGML_OP_NORM_BACK`,
`GGML_OP_GROUP_NORM_BACK`, plus composed `CONCAT` / `UPSCALE` gradients), the
bundled ggml was extended so the SD UNet autodiff graph runs end to end:

* **In-place operators are disabled while training.** `ggml_set_inplace_enabled(false)`
  makes the `*_inplace` constructors allocate a distinct tensor instead of a view
  of their input, because `ggml_build_backward_expand` cannot differentiate views.
  The training code disables them for the duration of the run and restores the
  default afterwards.
* **`GGML_UNARY_OP_GELU_QUICK` has a backward implementation**
  (`y' = s + 1.702 x s (1 - s)`, `s = sigmoid(1.702 x)`). The SD cross-attention
  feed-forward uses exact GELU, which has no differentiable primitive, so the
  training context (`GGMLRunnerContext::training`) swaps it for the quick variant.
* **`GGML_OP_CONT` and the gradient accumulators tolerate strided gradients.**
  The backward pass materializes non-contiguous `CONT` gradients and normalizes
  gradient contributions in `ggml_add_or_set` / `ggml_sub_or_set`, which the CPU
  binary kernels require.

## Notes and limitations

* Only the diffusion UNet is trained. The text encoder and VAE stay frozen and
  are used only during preprocessing.
* Quantized (Q8_0 / Q4_0) bases are supported through the separate LoRA branch
  described above; the frozen base itself is never dequantized to F32.
* `fp32` base weights are the highest quality but require the most RAM.
* Training is CPU-only in this build; the same code path works on GPU backends
  once the new ops are registered for them.
