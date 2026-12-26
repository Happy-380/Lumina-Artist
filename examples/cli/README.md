# Usage

For detailed command-line arguments, run:

```bash
./Lumina-Artist-Bin/Lumina-Artist-Cli -h
```

Models live in `Lumina-Artist-Bin/models/`. When run from `Lumina-Artist-Bin`,
the defaults for LoRA (`--lora-model-dir`), upscalers (`--hires-upscalers-dir`)
and model auto-discovery are the relative `./models` folder. If `-m` /
`--model` is omitted for image/video generation, the CLI picks the first
checkpoint found in `./models`.

Logging defaults to `info`. Use `--log-level <level>` to select `debug`, `verbose`,
`info`, `warn`, or `error` (from most to least detailed). Each level includes
messages at that level and all less detailed levels. `-v` and `--verbose` are
equivalent to `--log-level verbose`. If repeated, the last logging option wins.

For direct image repair or automatic post-generation YOLOv8 detection followed by cropped inpainting, see
[ADetailer](../../wikis/adetailer.md).

Use repeatable `--image-preprocess` rules to select resizing, cropping, padding,
and resampling separately for each image input. Add `canny=true` to any input
rule for edge detection. See
[Image preprocessing](../../wikis/image_preprocessing.md) for input selectors,
input defaults, downstream model processing, mask alignment, and examples.

Metadata mode inspects PNG/JPEG container metadata without loading any model:

```bash
./Lumina-Artist-Bin/Lumina-Artist-Cli -M metadata --image ./output.png
./Lumina-Artist-Bin/Lumina-Artist-Cli -M metadata --image ./output.jpg --metadata-format json
./Lumina-Artist-Bin/Lumina-Artist-Cli -M metadata --image ./output.png --metadata-raw
./Lumina-Artist-Bin/Lumina-Artist-Cli -M metadata --image ./output.png --metadata-all
```

For completely black or white images or videos, NaNs, and the `--linear-scale` /
`--attn-scale` workaround, see [Troubleshooting](../../wikis/troubleshooting.md).
