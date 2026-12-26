# How to Use

MiniT2I uses a MiniT2I diffusion transformer and `google/flan-t5-large` as the text encoder.

## Download weights

- Download MiniT2I diffusion model
    - safetensors: https://huggingface.co/MiniT2I/MiniT2I/tree/main/minit2i-b-16/transformer (`diffusion_pytorch_model.safetensors`)
- Download flan-t5-large text encoder
    - safetensors: https://huggingface.co/google/flan-t5-large/tree/main (`model.safetensors`)

## Examples

### Mac Metal

```
./Lumina-Artist-Bin/Lumina-Artist-Cli \
  --backend metal \
  --diffusion-model Lumina-Artist-Bin/models/minit2i/diffusion_pytorch_model.safetensors \
  --t5xxl Lumina-Artist-Bin/models/flan-t5-large/model.safetensors \
  --prompt "a cat" \
  --steps 100 \
  --cfg-scale 6 \
  --width 512 \
  --height 512 \
  --seed 42 \
  --sampling-method euler \
  --rng cpu \
  --output minit2i_metal.png \
  --threads 8
```

### CUDA with diffusion flash attention

```
./Lumina-Artist-Bin/Lumina-Artist-Cli \
  --diffusion-model Lumina-Artist-Bin/models/minit2i/diffusion_pytorch_model.safetensors \
  --t5xxl Lumina-Artist-Bin/models/flan-t5-large/model.safetensors \
  --prompt "a cat" \
  --steps 100 \
  --cfg-scale 6 \
  --width 512 \
  --height 512 \
  --seed 42 \
  --sampling-method euler \
  --diffusion-fa \
  --output minit2i_cuda.png
```
