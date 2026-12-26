# Contributing to Lumina-Artist

Lumina-Artist is maintained by **Happy-380**. The project is a CPU-first
distribution of [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp)
with a desktop UI, in-process LoRA training, an embedded WebUI and the lossless
`.lumina` model container.

By participating, you agree that your contribution is released under this
repository's [GNU AGPL-3.0](LICENSE). See [CONTRIBUTORS.md](CONTRIBUTORS.md) for
the maintainer, community credits and upstream acknowledgements.

## Before You Start

- Search existing issues and PRs before opening a new one.
- Open an issue first for broad refactors, model-format changes, GUI redesigns or
  anything that changes public CLI / API behavior.
- Keep each PR focused on one clear change. Large mixed PRs are difficult to
  review and may be split or closed.
- Do not commit model weights, generated images/videos, the promotional video,
  the `.promo` project, build outputs or local absolute paths. The canonical model
  directory `Lumina-Artist-Bin/models/` is intentionally git-ignored.

## Build and Verify

Windows x64 with MSVC + Ninja:

```bat
scripts\build_lumina.bat
```

Build only the affected targets, for example:

```bat
scripts\build_lumina.bat build-lumina sd-desktop sd-train
```

Before submitting, run the headless checks that cover the changed area:

```bat
Lumina-Artist-Bin\Lumina-Artist-GUI.exe --self-test
Lumina-Artist-Bin\Lumina-Artist-Train.exe --self-test
Lumina-Artist-Bin\Lumina-Artist-Cli.exe --version
Lumina-Artist-Bin\Lumina-Artist-Server.exe --version
```

The `--self-test` path must not create a window or a GPU device. For UI changes,
verify both `LUMINA_LANG=en` and `LUMINA_LANG=zh`; for About-page changes,
exercise `LUMINA_UI_TAB` as well. Include the exact commands and key output in
the PR description. Do not include local test scripts or generated artifacts.

For inference or training changes, report the model (family and quantization),
hardware, thread count, command line and relevant logs. For visual changes,
include a screenshot only if it does not contain private data or model weights.

## Code Style

Format code with `.clang-format` (Chromium base, 4-space indent, no tabs) before
opening a PR:

```sh
scripts/format-code.sh
```

or on Windows:

```powershell
scripts/format-code.ps1
```

Keep new code C++17-compatible. Naming conventions:

- `PascalCase` for class/struct/type names.
- Preserve common abbreviations in uppercase inside PascalCase names: `SD`, `API`,
  `HTTP`, `JSON`, `RGB`, `VAE`, `TAE`, `LoRA`, `WebP`.
- `snake_case` for functions, methods, variables and file names unless an existing
  API requires otherwise.
- Trailing underscore for private data members, e.g. `hidden_size_`.
- `.hpp` for model headers under `src/model/`; `.h` for other C/C++ headers.
- Macro-based include guards in the form `__SD_{PATH}__`; do not introduce
  new `#pragma once`.
- Prefer `static` file-local functions or an explicit named namespace over new
  anonymous namespaces.
- Do not submit PRs that only reformat existing code to match current style.

Model integrations should follow the model config and weight detection rules in
[`wikis/model_config.md`](wikis/model_config.md). New tokenizer data must be
external by default; do not add embedded vocabularies solely for a less common
model. The embedded-data allowlist and exceptions are documented in the upstream
`stable-diffusion.cpp` contributing guide and should be discussed with the
maintainer before changing.

## UI and i18n

Desktop UI text lives in [`examples/common/gui/lumina_i18n.cpp`](examples/common/gui/lumina_i18n.cpp).
When adding a string:

- Add the field to `Strings` in `lumina_i18n.h` and provide both English and
  Chinese initializers.
- Prefer compact labels; do not put long usage instructions into the About page.
- Check that the font atlas covers the new text; `--self-test` reports
  `missing_glyphs` and must report `0`.
- Keep the GUI usable in light and dark themes and at the tested 1280×720
  resolution.

## Third-party Dependencies

Do not submit PRs that update `ggml`; it is updated only after local validation by
the maintainer. Open an issue before proposing any other dependency update,
including `thirdparty/imgui`, `libwebp`, `libwebm`, `cpp-httplib`, `nlohmann/json`
or the tokenizer-related libraries. New dependencies need a clear license,
maintenance and binary-size justification.

See [Third-party libraries](README.md#third-party-libraries) and
[`thirdparty/README.md`](thirdparty/README.md) for the current list.

## AI-Assisted Contributions

AI tools may be used to assist development, but the human contributor is
responsible for the correctness of every changed line. Review generated code
thoroughly, run the relevant tests, and do not list AI tools as co-authors.
Do not submit code you do not understand, meaningless experiments, temporary test
code or unrelated generated output.

## Security and Configuration

- Do not commit secrets, API keys, credentials or private model paths.
- Do not commit model weights, videos or other large binary assets unless an
  intentional release asset is discussed first.
- Keep error messages actionable and avoid leaking local filesystem paths in
  public logs.

## Credits

Maintainer: [Happy-380](https://github.com/Happy-380). Contributions are listed
in [CONTRIBUTORS.md](CONTRIBUTORS.md); upstream projects are acknowledged there
as well.
