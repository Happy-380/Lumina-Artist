# Lumina-Artist

<p align="center">
  <img src="resources/lumina-icon.png" width="120" alt="Lumina-Artist icon" />
</p>

<p align="center">
  <strong>A CPU-first stable-diffusion.cpp distribution with desktop UI, LoRA training, WebUI and a lossless model container.</strong><br />
  <strong>以 CPU 为先的 stable-diffusion.cpp 发行版：桌面 UI、LoRA 训练、WebUI 与无损模型容器。</strong>
</p>

<p align="center">
  <a href="#中文">中文</a> · <a href="#english">English</a>
</p>

<p align="center">
  Maintainer <a href="https://github.com/Happy-380">Happy-380</a> ·
  <a href="https://github.com/Happy-380/Lumina-Engine">Lumina-Engine</a> ·
  <a href="https://space.bilibili.com/3546376302496335">Bilibili</a> ·
  <a href="https://afdian.com/a/lumi_380">Afdian</a> ·
  <a href="CONTRIBUTORS.md">Contributors</a>
</p>

> **模型统一存放位置 / Canonical model location:** `Lumina-Artist-Bin/models/`
> （相对仓库根目录 / relative to the repository root）。
> All checkpoints, LoRA adapters, ESRGAN/TAESD weights, `adapters.txt` and
> `lumina_manifest.txt` belong in this directory. Model weights stay ignored by
> `.gitignore` and are not uploaded to the repository; see
> [Where to download models](#where-to-download-models). Never hard-code an
> absolute path in configs or scripts — use `Lumina-Artist-Bin/models` from the
> repo root, or `./models` when the working directory is `Lumina-Artist-Bin`.
>
> 所有模型文件都放在 `Lumina-Artist-Bin/models/`。模型权重由 `.gitignore` 忽略，
> 不会上传到仓库，下载来源见[模型从哪里下载](#模型从哪里下载)。不要在配置里写死
> 盘符或绝对路径。

---

## 中文

### 这是什么

Lumina-Artist 是基于 [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp)
的定制发行版，面向 **Windows x64、CPU、8 GB 内存、无独立显卡** 的环境。当前版本为
**Build 13**，包含四个程序：

| CMake target | 可执行文件 | 用途 |
|---|---|---|
| `sd-desktop` | `Lumina-Artist-GUI.exe` | 生成 / 压缩 / 适配器 / 图生图桌面 GUI |
| `sd-train` | `Lumina-Artist-Train.exe` | LoRA 训练 GUI + 训练 CLI |
| `sd-cli` | `Lumina-Artist-Cli.exe` | 命令行推理 / 转换 / 超分 |
| `sd-server` | `Lumina-Artist-Server.exe` | HTTP 服务 + 内嵌 WebUI |

核心推理和训练都在 C/C++ 进程内完成；推理不需要 Python 运行时。仓库**不包含模型权重**，
模型需要自行下载并放入上面的统一目录。

### 主要特性

- **CPU 优先**：SD1.5（Q8_0）和 SDXL（Q4_0）的 CPU 推理；VAE、ESRGAN、TAESD 均为可选组件。
- **适配器**：内置 20 个 LoRA（18 个 SD1.5 + 2 个 SDXL Lightning），可按权重叠加；
  `adapters.txt` 提供触发词、推荐步数 / CFG / 采样器和中英双语用途说明。
- **桌面 GUI**：Dear ImGui + D3D11，三列布局（导航 / 参数 / 结果），中英文界面、
  跟随系统的浅色 / 深色主题、生成进度、模型下拉、适配器卡片、图生图、压缩工具，以及
  TAESD / VAE 分块的低内存解码开关。
- **训练 GUI**：同一套界面的 Train / Dataset / Config / About 分区，支持预处理缓存、
  宽高比分桶、高分辨率训练辅助和训练后导出 / 合并。
- **内嵌 WebUI**：Server 在 `/` 与 `/ui` 提供单文件网页界面；无需 pnpm 也能使用。
  支持按需加载模型、LRU 驻留、异步任务、真实 `step/total` 进度和实时预览。
- **服务端 API**：原生 `/sdcpp/v1/...`，并兼容 OpenAI `/v1/images/...` 和
  A1111 `/sdapi/v1/...` 常用接口；默认端口 **35020**。
- **无损模型容器 `.lumina`**：不量化、不剪枝，只做可逆字节重排 + DEFLATE；
  加载时按魔数自动识别，路径和普通模型完全一样。
- **低内存路线**：大画布先生成低分辨率，再用 Real-ESRGAN 放大；OOM 时才建议开启
  VAE tiling。ESRGAN 分块会按输入尺寸自适应。
- **无窗口自测**：GUI / Train 的 `--self-test` 不创建窗口、不创建 GPU 设备，可用于 CI
  或远程验证字体、布局、UTF-8 和路线选择。

### 当前状态与适用环境

- 当前构建：**Build 13**（`src/build_version.h` 为唯一显示版本）。
- 本机验证环境：Windows 10/11 x64，Intel i5-10400（6 核 12 线程），8 GB RAM，
  Intel UHD 630，无 CUDA。CPU 推理是主要目标；GPU 后端属于上游能力，未在本机验证。
- 当前本地模型覆盖 SD1.5 / SDXL；上游还支持更多模型家族，但需要相应的权重和配置。
- 桌面 GUI 依赖 Win32 + Direct3D 11，因此只在 Windows 上构建；CLI / Server / 训练核心
  的 CMake 工程本身可移植。

### 目录结构

```text
.
├── CMakeLists.txt              # 顶层构建配置
├── CONTRIBUTING.md             # 贡献指南
├── CONTRIBUTORS.md             # 维护者、社区贡献者与上游致谢
├── examples/
│   ├── cli/                    # CLI
│   ├── desktop/                # 生成 GUI
│   ├── train/                  # 训练 GUI / CLI
│   ├── server/                 # HTTP 服务 + 内嵌 WebUI
│   └── common/gui/             # ImGui/D3D11 宿主、i18n、主题、无窗口自测
├── src/                        # 推理、模型加载、训练、.lumina 容器
├── ggml/                       # 补丁版 GGML 子模块
├── thirdparty/                 # ImGui、libwebp、libwebm 等
├── scripts/
│   ├── build_lumina.bat        # Windows MSVC + Ninja 一键构建
│   ├── lumina_pack.py          # .lumina 打包
│   └── lumina_unpack.py        # .lumina 解包 / 校验
├── resources/                  # 程序图标（lumina.ico / lumina-icon.png）
├── logo/                       # 原始 logo 素材
├── assets/                     # 文档截图与示例素材
├── wikis/                      # 构建、训练、量化、模型说明等专题文档
├── Lumina-Artist-Bin/          # 可执行文件、模型元数据 + models（模型权重被 Git 忽略）
├── build-lumina/               # CMake/Ninja 中间产物（Git 忽略）
└── .promo/                     # 本地宣传片工程（Git 忽略）
```

`Lumina-Artist-Bin/` 下的可执行文件和 `models` 元数据可被 Git 跟踪；模型权重、
`build-lumina/` 和视频/宣传片工程仍在 `.gitignore` 中。README 和文档里所有路径都按
**仓库根目录**理解。

### 模型文件放在哪里

**唯一推荐位置：`Lumina-Artist-Bin/models/`**（相对路径，不写死盘符或绝对路径）。

```text
Lumina-Artist-Bin/
└── models/
    ├── stable-diffusion-v1-5-Q8_0.gguf.lumina              # SD1.5 底模
    ├── stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina       # SDXL 底模
    ├── realism-*.safetensors.lumina                         # SD1.5 写实适配器
    ├── anime-*.safetensors.lumina                           # SD1.5 动漫适配器
    ├── style-*.safetensors.lumina                           # SD1.5 画风适配器
    ├── accel-*.safetensors.lumina                           # 少步 / Lightning 适配器
    ├── RealESRGAN_x4plus.pth.lumina                         # ESRGAN x4 超分
    ├── taesd_decoder.safetensors.lumina                     # SD1.5 TAESD
    ├── taesdxl_decoder.safetensors.lumina                   # SDXL TAESD
    ├── adapters.txt                                         # 适配器提示词模板
    └── lumina_manifest.txt                                  # 容器 / 解压哈希清单
```

| 文件 | 说明 |
|---|---|
| `stable-diffusion-v1-5-Q8_0.gguf.lumina` | SD1.5 通用底模，约 1.6 GB；写实效果搭配 `realistic-vision-lora` |
| `stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina` | SDXL 底模，约 3.3 GB；推荐配 Lightning 少步适配器 |
| `realism-` / `anime-` / `style-` / `accel-*.safetensors.lumina` | 共 20 个适配器；`accel-lightning-sdxl-4/8step` 仅用于 SDXL |
| `RealESRGAN_x4plus.pth.lumina` | 大画布超分；`RealESRGAN_x2` 架构不兼容，不建议使用 |
| `taesd_*.lumina` / `taesdxl_*.lumina` | 可选的快速 VAE 解码器；SDXL 用 TAESDXL |
| `adapters.txt` | 触发词 / 推荐步数 / CFG / 采样器 / 用途说明 |
| `lumina_manifest.txt` | 每个 `.lumina` 的容器大小、容器 SHA-256、解压后大小和 SHA-256 |

**重要：**

- 仓库不附带模型权重，`.gitignore` 也继续忽略 `Lumina-Artist-Bin/models/` 下的模型
  文件，因此它们不会被提交或上传。请按下方「模型从哪里下载」下载并放入该目录；模型
  各自的许可证以原发布页为准。
- `.lumina` 是**无损**容器，原始 `.gguf` / `.safetensors` / `.pth` 也可以直接使用；
  加载器按文件头识别，不需要改命令。当前本机模型集约 **6.7 GB / 32 个文件**。
- 新增模型时保持原文件名（`.lumina` 文件名为 `<原名>.lumina`），并更新 `adapters.txt`
  （适配器）或 `lumina_manifest.txt`（容器哈希），GUI / WebUI 会自动扫描。
- GUI / Train 启动时会切换到 exe 所在目录并使用相对 `./models`；从仓库根启动也一样。
  CLI / Server 不会自动切换目录：在仓库根运行时请显式传
  `Lumina-Artist-Bin\models`，在 `Lumina-Artist-Bin` 内运行时可传 `models` 或省略
  （默认 `./models`）。
- 可用 `LUMINA_MODELS_DIR` 覆盖 GUI / Train 的模型目录（仅用于自动发现失败时）。
- Server 的 `--models-dir` 会递归扫描；LoRA 只接受文件名含 `lora` / `lycoris` /
  `adapter` 的文件，超分模型按文件名中的 `x2/x4/x8` 推断倍率。

**适配器审计（2026-11-11）：** 本机适配器由 23 个减至 20 个。`realism-photo-lora`
因面部严重畸变删除；`style-cubism-lora` 与 `style-illustration-lora` 在运行时
应用 LoRA 阶段即崩溃，已删除。4 步 Hyper / SDXL Lightning 与对应 8 步模型在
384²/768² 下对比，质量可接受，二者均保留。当前提示词模板见
`Lumina-Artist-Bin/models/adapters.txt`。

### 模型从哪里下载

仓库不附带模型权重。请把下载的文件放到相对仓库根目录的 `Lumina-Artist-Bin/models/`；
该目录下的模型文件被 `.gitignore` 忽略，**不会被提交或上传到仓库**。下表列出每个权重
的上游下载页和原始文件名（上游地址于 2026-12-26 核对；仓库若改名，以发布页为准）。

下载后，把原始文件重命名为下表第一列的名字，再放入 `Lumina-Artist-Bin/models/`。原始
`.gguf` / `.safetensors` / `.pth` 可直接使用；也可以用
`python scripts/lumina_pack.py Lumina-Artist-Bin/models/<文件名>` 无损压缩，得到本地
当前使用的同名 `.lumina` 文件（在文件名末尾追加 `.lumina`）。两种形式加载器都能识别。
Hugging Face 无法直连时，可使用 `hf-mirror.com` 上的同名仓库。

| 放入 `Lumina-Artist-Bin/models/` 后的文件名 | 上游下载页 → 原始文件名 |
|---|---|
| `stable-diffusion-v1-5-Q8_0.gguf` | ModelScope [`gpustack/stable-diffusion-v1-5-GGUF`](https://www.modelscope.cn/models/gpustack/stable-diffusion-v1-5-GGUF) → `stable-diffusion-v1-5-Q8_0.gguf` |
| `stable-diffusion-xl-base-1.0-Q4_0.gguf` | ModelScope [`gpustack/stable-diffusion-xl-base-1.0-GGUF`](https://www.modelscope.cn/models/gpustack/stable-diffusion-xl-base-1.0-GGUF) → `stable-diffusion-xl-base-1.0-Q4_0.gguf` |
| `accel-lcm-sd15-lora.safetensors` | Hugging Face [`latent-consistency/lcm-lora-sdv1-5`](https://huggingface.co/latent-consistency/lcm-lora-sdv1-5) → `pytorch_lora_weights.safetensors` |
| `accel-hyper-4step-lora.safetensors` | Hugging Face [`ByteDance/Hyper-SD`](https://huggingface.co/ByteDance/Hyper-SD) → `Hyper-SD15-4steps-lora.safetensors` |
| `accel-hyper-8step-lora.safetensors` | Hugging Face [`ByteDance/Hyper-SD`](https://huggingface.co/ByteDance/Hyper-SD) → `Hyper-SD15-8steps-CFG-lora.safetensors` |
| `accel-lightning-sdxl-4step-lora.safetensors` | ModelScope [`AI-ModelScope/SDXL-Lightning`](https://www.modelscope.cn/models/AI-ModelScope/SDXL-Lightning) → `sdxl_lightning_4step_lora.safetensors` |
| `accel-lightning-sdxl-8step-lora.safetensors` | ModelScope [`AI-ModelScope/SDXL-Lightning`](https://www.modelscope.cn/models/AI-ModelScope/SDXL-Lightning) → `sdxl_lightning_8step_lora.safetensors` |
| `realistic-vision-lora.safetensors` | Hugging Face [`FirstLast/RealisticVision-LoRA-lidrs-4`](https://huggingface.co/FirstLast/RealisticVision-LoRA-lidrs-4) → `pytorch_lora_weights.safetensors` |
| `anime-ghibli-lora.safetensors` | Hugging Face [`artificialguybr/StudioGhibli.Redmond 1.5V`](https://huggingface.co/artificialguybr/studioghibli-redmond-1-5v-studio-ghibli-lora-for-liberteredmond-sd-1-5) → `StudioGhibliRedmond-15V-LiberteRedmond-StdGBRedmAF-StudioGhibli.safetensors` |
| `anime-ghibli-iv-lora.safetensors` | Hugging Face [`osmr/stable-diffusion-v1-5-lora-iv-ghibli`](https://huggingface.co/osmr/stable-diffusion-v1-5-lora-iv-ghibli) → `pytorch_lora_weights.safetensors` |
| `anime-shinkai-lora.safetensors` | Hugging Face [`KIMCAHLLIE/shinkai-style-lora`](https://huggingface.co/KIMCAHLLIE/shinkai-style-lora) → `pytorch_lora_weights.safetensors` |
| `style-pixel-art-lora.safetensors` | Hugging Face [`artificialguybr/PixelArt.Redmond 1.5V`](https://huggingface.co/artificialguybr/pixelartredmond-1-5v-pixel-art-loras-for-sd-1-5) → `PixelArtRedmond15V-PixelArt-PIXARFK.safetensors` |
| `style-coloring-book-lora.safetensors` | Hugging Face [`artificialguybr/ColoringBook.Redmond 1.5V`](https://huggingface.co/artificialguybr/coloringbook-redmond-1-5v-coloring-book-lora-for-liberteredmond-sd-1-5) → `ColoringBookRedmond15V-LiberteRedmond-ColoringBookAF.safetensors` |
| `style-3d-render-lora.safetensors` | Hugging Face [`artificialguybr/3D.Redmond 1.5V`](https://huggingface.co/artificialguybr/3d-redmond-1-5v-3d-render-style-for-liberte-redmond-sd-1-5) → `3DRedmond15V-LiberteRedmond-3DRenderStyle-3DRenderAF.safetensors` |
| `style-storybook-lora.safetensors` | Hugging Face [`artificialguybr/Storybook.Redmond 1.5`](https://huggingface.co/artificialguybr/storybookredmond-1-5-version-storybook-kids-lora-style-for-sd-1-5) → `StoryBookRedmond15-KidsRedmAF-KidsBook.safetensors` |
| `style-cute-cartoon-lora.safetensors` | Hugging Face [`artificialguybr/CuteCartoon.Redmond 1.5V`](https://huggingface.co/artificialguybr/cutecartoon-redmond-1-5v-cute-cartoon-lora-for-liberteredmond-sd-1-5) → `CuteCartoon15V-LiberteRedmodModel-Cartoon-CuteCartoonAF.safetensors` |
| `style-watercolor-lora.safetensors` | Hugging Face [`nestor2509/watercolor-sd15-lora`](https://huggingface.co/nestor2509/watercolor-sd15-lora) → `pytorch_lora_weights.safetensors` |
| `style-sketch-lora.safetensors` | Hugging Face [`jordanhilado/sd-1-5-sketch-lora`](https://huggingface.co/jordanhilado/sd-1-5-sketch-lora) → `pytorch_lora_weights.safetensors` |
| `style-monet-oil-lora.safetensors` | Hugging Face [`J-YOON/lora-monet-sd1.5`](https://huggingface.co/J-YOON/lora-monet-sd1.5) → `pytorch_lora_weights.safetensors` |
| `style-retro-cgi-lora.safetensors` | Hugging Face [`MagiMas/retrocgi_sd15_lora`](https://huggingface.co/MagiMas/retrocgi_sd15_lora) → `retrocgi_sd15_v1.safetensors` |
| `style-cyberpunk-lora.safetensors` | Hugging Face [`mnemic/CyberpunkWorld-SD1.5-LoRA`](https://huggingface.co/mnemic/CyberpunkWorld-SD1.5-LoRA) → `CyberpunkWorld.safetensors` |
| `style-illusion-lora.safetensors` | Hugging Face [`Norod78/SD15-IllusionDiffusionPattern-LoRA`](https://huggingface.co/Norod78/SD15-IllusionDiffusionPattern-LoRA) → `SD15-IllusionDiffusionPattern-LoRA.safetensors` |
| `taesd_decoder.pth`、`taesd_encoder.pth`、`taesdxl_decoder.pth`、`taesdxl_encoder.pth` | GitHub [`madebyollin/taesd`](https://github.com/madebyollin/taesd) → 同名 `.pth` 文件 |
| `RealESRGAN_x4plus.pth` | ModelScope [`AI-ModelScope/RealESRGAN_x4plus`](https://www.modelscope.cn/models/AI-ModelScope/RealESRGAN_x4plus) → `RealESRGAN_x4plus.pth` |

补充说明：

- TAESD 的 `.pth` 可直接使用；SD1.5 的 `--taesd` 使用 `taesd_decoder.*`，SDXL 使用
  `taesdxl_decoder.*`。本地另有由 `.pth` 转换得到的
  `taesd_decoder.safetensors` 和 `taesdxl_decoder.safetensors` 两个解码器版本
  （转换方法见 `HANDOVER.md` 第 10.6 节），当前与 `.pth` 一并压缩为 `.lumina` 存放。
- `RealESRGAN_x2.pth` 来自 ModelScope `AI-ModelScope/Real-ESRGAN`；它与当前加载器
  不兼容，不需要下载，对应的 `RealESRGAN_x2.pth.lumina` 可删除。
- 模型许可证独立于本仓库的 AGPL-3.0，以各上游发布页为准；本仓库不随 Git 分发这些
  权重。

### 快速开始

#### 1. 构建

Windows（MSVC + Ninja）：

```bat
scripts\build_lumina.bat
```

脚本会调用本机的 `vcvars64.bat`，用 Release + Ninja 构建全部四个目标，并输出到
`Lumina-Artist-Bin\`。也可以只构建部分目标：

```bat
scripts\build_lumina.bat build-lumina sd-cli sd-desktop sd-train sd-server
```

需要：Windows x64、Visual Studio（C++ 桌面工作负载）、CMake ≥ 3.13、Ninja、Git。
`scripts\build_lumina.bat` 中写死了本机的 VS 路径；换机器时请修改其中的 `VCVARS`。
等价的手动命令：

```bat
cmake -S . -B build-lumina -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DSD_BUILD_EXAMPLES=ON -DSD_BUILD_TRAINING=ON -DSD_BUILD_DESKTOP=ON
cmake --build build-lumina --target sd-cli sd-desktop sd-train sd-server -j 6
```

`SD_BUILD_DESKTOP=ON` 需要 `thirdparty/imgui`；缺失时只跳过桌面 GUI。四个 exe 的程序图标
来自 `resources/lumina.ico`（资源 ID 101），由 CMake 自动嵌入。

#### 2. 放置模型

把模型按上一节放入 `Lumina-Artist-Bin\models\`（目录不存在时先执行
`mkdir Lumina-Artist-Bin\models`）。首次使用可先只放一个底模 + `realistic-vision-lora`，
验证流程后再加 SDXL 和其他适配器。

#### 3. 桌面 GUI

在资源管理器中双击：

```text
Lumina-Artist-Bin\Lumina-Artist-GUI.exe
```

无参数启动 GUI；有参数时按 CLI 处理。Train GUI：

```text
Lumina-Artist-Bin\Lumina-Artist-Train.exe
```

#### 4. CLI 出图

在仓库根目录执行（SD1.5 + 写实适配器）：

```bat
Lumina-Artist-Bin\Lumina-Artist-Cli.exe ^
  -m Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina ^
  --adapter Lumina-Artist-Bin\models\realistic-vision-lora.safetensors.lumina:0.7 ^
  -p "RAW photo, portrait of a beautiful woman, natural window light, sharp focus" ^
  -n "worst quality, low quality, blurry, deformed, plastic" ^
  -o out.png -W 512 -H 512 --steps 24 ^
  --sampling-method dpm++2m --cfg-scale 7 -s 1234 -t 12 --fa
```

`--adapter 路径:权重` 可重复叠加；也可以使用提示词里的
`<lora:realistic-vision-lora:0.7>`（配合 `--lora-model-dir Lumina-Artist-Bin\models`）。
`--help` 查看全部参数。

#### 5. Server / WebUI

在仓库根目录执行：

```bat
Lumina-Artist-Bin\Lumina-Artist-Server.exe ^
  --models-dir Lumina-Artist-Bin\models ^
  --lora-model-dir Lumina-Artist-Bin\models ^
  --hires-upscalers-dir Lumina-Artist-Bin\models ^
  --listen-ip 127.0.0.1 --listen-port 35020 -t 12 --fa
```

浏览器打开 `http://127.0.0.1:35020/` 或 `http://127.0.0.1:35020/ui`。
`-m` 是可选的默认模型；服务启动时**不加载**模型，第一次生成时才按需加载。
`GET /sdcpp/v1/capabilities`、`GET /sdcpp/v1/models` 可用于检查发现结果。

#### 6. LoRA 训练

训练分两步：先预处理，再训练。示例使用仓库内的 SD1.5 底模和外部数据集目录
（数据集不放进仓库）：

```bat
Lumina-Artist-Bin\Lumina-Artist-Train.exe preprocess ^
  --model Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina ^
  --dataset <dataset-dir> --resolution 512

Lumina-Artist-Bin\Lumina-Artist-Train.exe train ^
  --model Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina ^
  --dataset <dataset-dir> --output out ^
  --precision fp16 --rank 16 --alpha 16 --lr 1e-4 --steps 2000 --threads 12
```

数据集可递归扫描 `.png/.jpg/.jpeg/.webp/.bmp`，每张图配同名 `.txt`（或含
`caption`/`prompt`/`text` 的 `.json`）。默认开启宽高比分桶；`--no-bucketing` 强制方形。
CPU 训练很慢（本机 256×256、6 线程约 40 秒/步），先用小分辨率、少步数跑通流程。
完整参数见 [`wikis/training.md`](wikis/training.md) 和
[`wikis/training_dataset_gui.md`](wikis/training_dataset_gui.md)。

### 低内存模式（8 GB）

在本机 8 GB 内存、单张图、batch 1、`--fa` 的条件下，实测峰值 RSS 约为：

| 场景 | 分辨率 / 步数 | 峰值 |
|---|---|---:|
| SD1.5 + 普通 VAE | 512² / 16 | ≈ 5.0 GB |
| SD1.5 + `--taesd taesd_decoder.safetensors.lumina` | 512² / 16 | ≈ 3.9 GB |
| SDXL + Lightning + `--taesd taesdxl_decoder.safetensors.lumina` | 768² / 4–8 | ≈ 4.6–5.4 GB |

`--taesd` 能显著降低解码阶段的内存占用，速度也通常更快，但会改变细节；定稿前建议用普通
VAE 再生成一次。只有在仍然 OOM 时才加 `--vae-tiling --vae-relative-tile-size 2`（更慢）。
GUI 的模型卡片现在提供这两个开关；CLI 和 Server/WebUI 使用相同的底层参数
（`--taesd` 与 `--vae-tiling --vae-relative-tile-size 2`）。峰值会随图像尺寸、模型、
线程和系统内存压力变化，表中数字只用于量级参考。

### `.lumina` 无损容器

`.lumina` 只改变存储编码，不改变任何权重。打包 / 解包需要 Python 3 + NumPy：

```bat
python scripts\lumina_pack.py Lumina-Artist-Bin\models\my-model.safetensors
python scripts\lumina_unpack.py unpack Lumina-Artist-Bin\models\my-model.safetensors.lumina restored.safetensors
python scripts\lumina_unpack.py verify Lumina-Artist-Bin\models\my-model.safetensors.lumina
```

打包默认保留原文件，并生成 `<原文件名>.lumina`。用
`Lumina-Artist-Bin\models\lumina_manifest.txt` 中的 `decompressed_sha256` 校验还原结果。
GGUF/safetensors 会直接解码到内存；`.pth` 使用 `%TEMP%` 临时文件。

### 自测与验证

```bat
Lumina-Artist-Bin\Lumina-Artist-GUI.exe --self-test
Lumina-Artist-Bin\Lumina-Artist-Train.exe --self-test
Lumina-Artist-Bin\Lumina-Artist-Cli.exe --version
Lumina-Artist-Bin\Lumina-Artist-Server.exe --version
```

自测不创建窗口、不创建 GPU 设备；适合远程或低内存环境。服务端启动后可请求
`/sdcpp/v1/capabilities` 检查模型 / 适配器数量。

### 已知限制

- CPU 推理和训练都较慢；8 GB 内存下需控制分辨率、步数和常驻模型数量。
- 本机验证以 SD1.5 / SDXL 为主；其他模型家族需要自行准备权重并确认兼容性。
- `--fa` 会轻微改变数值结果；需要严格复现旧图时不要开启。
- `--vae-tiling` 仅在 OOM 时使用；大图优先走 SDXL / ESRGAN 路线。
- `RealESRGAN_x2` 与当前架构不兼容，使用 `RealESRGAN_x4plus`。
- 桌面 GUI 仅支持 Windows；CLI / Server 可在其他平台用 CMake 构建。
- 模型权重、生成结果、宣传片和 `.promo` 视频工程不进入 Git；模型许可证独立于本仓库。

### 第三方库引用

桌面 GUI 使用 **Dear ImGui** + **Direct3D 11** 构建；推理 / 训练引擎基于
**stable-diffusion.cpp** 与 **ggml**。主要第三方组件如下：

| 组件 | 用途 | 许可证 |
|---|---|---|
| Dear ImGui 1.90.9 | 桌面 UI（Win32 / DX11 后端） | MIT |
| Direct3D 11 | Windows 图形 API / 渲染后端 | Microsoft Windows SDK（系统组件） |
| stable-diffusion.cpp | 扩散模型推理 / 训练基础 | MIT |
| ggml | 张量计算与 CPU 后端 | MIT |
| libwebp | WebP 图像 I/O | BSD-3-Clause |
| libwebm | WebM 视频输出 | BSD-3-Clause |
| cpp-httplib | HTTP 服务 | MIT |
| nlohmann/json | JSON 解析 | MIT |
| stb_image / stb_image_write / stb_image_resize | 图像读写 / 缩放 | MIT 或 Public Domain |
| miniz | DEFLATE / zlib 子集 | Public Domain / Unlicense |
| kuba--/zip | ZIP 读写 | MIT |
| Oniguruma | 正则 / 分词 | BSD-2-Clause |
| utf8proc | Unicode 规范化 | MIT + Unicode Data License |
| darts-clone | 分词 Trie | BSD-3-Clause |

完整许可证文本见 [`thirdparty/README.md`](thirdparty/README.md)、各子目录及根目录 [`LICENSE`](LICENSE)。
`Direct3D 11` 是 Windows SDK 提供的系统 API，不是随仓库分发的独立库。

### 开发者与支持

Lumina-Artist 由 **Happy-380** 发起并维护。相关项目
[Lumina-Engine](https://github.com/Happy-380/Lumina-Engine) 是同一维护者的
LLM 推理 / 压缩 / 训练引擎，同样采用 AGPL-3.0；它与本仓库是相互独立的代码库。

- GitHub：[github.com/Happy-380](https://github.com/Happy-380)
- 更新 / 视频：[Bilibili](https://space.bilibili.com/3546376302496335)
- 捐赠 / 支持：[爱发电](https://afdian.com/a/lumi_380)

如果这个项目帮你节省了时间，欢迎在爱发电支持它继续维护。支持会优先用于
更多 CPU / 内存配置的测试、长时间回归、上游更新跟进和文档完善。赞助完全自愿，
不影响本项目的 AGPL-3.0 开源许可，也不解锁额外功能。

### 文档与许可

- 使用手册：[`使用指南.md`](使用指南.md)
- 后端 / 模型 / 实测记录：[`HANDOVER.md`](HANDOVER.md)
- 桌面 GUI 细节：[`HANDOVER_GUI.md`](HANDOVER_GUI.md)
- 构建专题：[`wikis/build.md`](wikis/build.md)
- 训练专题：[`wikis/training.md`](wikis/training.md)
- `.lumina`：[`wikis/lumina_compression.md`](wikis/lumina_compression.md)
- Server API：[`examples/server/README.md`](examples/server/README.md)、[`examples/server/api.md`](examples/server/api.md)
- 贡献指南：[`CONTRIBUTING.md`](CONTRIBUTING.md)
- 贡献者与上游致谢：[`CONTRIBUTORS.md`](CONTRIBUTORS.md)

代码采用 GNU AGPL-3.0，见 [`LICENSE`](LICENSE)；上游为
[leejet/stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp)。
模型、数据集和第三方组件的许可证由各自发布者决定。上游 stable-diffusion.cpp 的 MIT 许可文本保留在 [`LICENSES/MIT-stable-diffusion.cpp.txt`](LICENSES/MIT-stable-diffusion.cpp.txt)。

---

## English

### What this is

Lumina-Artist is a customized distribution of
[stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) aimed at
**Windows x64, CPU-only, 8 GB RAM** machines. The current build is **Build 13**
and ships four programs:

| CMake target | Binary | Purpose |
|---|---|---|
| `sd-desktop` | `Lumina-Artist-GUI.exe` | Generation / compression / adapters / img2img desktop UI |
| `sd-train` | `Lumina-Artist-Train.exe` | LoRA training GUI + training CLI |
| `sd-cli` | `Lumina-Artist-Cli.exe` | Command-line inference / conversion / upscaling |
| `sd-server` | `Lumina-Artist-Server.exe` | HTTP server + embedded WebUI |

Inference and training run in-process in C/C++; no Python runtime is needed for
inference. **Model weights are not included** in the repository; download them
and place them in the canonical directory described above.

### Highlights

- **CPU first**: SD1.5 (Q8_0) and SDXL (Q4_0) inference; optional VAE, ESRGAN and TAESD.
- **20 adapters**: 18 SD1.5 LoRAs + 2 SDXL Lightning LoRAs, stackable with per-adapter
  weights. `adapters.txt` stores trigger words, recommended steps/CFG/sampler and
  bilingual descriptions.
- **Desktop GUI**: Dear ImGui + D3D11, three-column layout (navigation / parameters /
  results), Chinese and English, system light/dark theme, progress, model picker,
  adapter cards, img2img, a compression tool and low-memory TAESD / VAE-tiling
  switches.
- **Training GUI**: Train / Dataset / Config / About sections, preprocessing cache,
  aspect-ratio bucketing, high-resolution aids, and export/merge after training.
- **Embedded WebUI**: served by the server at `/` and `/ui`; works without pnpm.
  On-demand model loading, LRU residency, async jobs, real `step/total` progress and
  live previews.
- **Server APIs**: native `/sdcpp/v1/...`, plus compatible OpenAI `/v1/images/...`
  and A1111 `/sdapi/v1/...` endpoints. Default port: **35020**.
- **Lossless `.lumina` container**: reversible byte transforms + DEFLATE, no
  quantization or pruning; detected by magic and used exactly like a normal model.
- **Low-memory routes**: generate at a lower resolution and upscale with
  Real-ESRGAN; enable VAE tiling only when needed. ESRGAN tiling is adaptive.
- **Headless self-test**: GUI/Train `--self-test` renders without a window or GPU
  device, covering fonts, layout, UTF-8 and route selection.

### Status and scope

- Current build: **Build 13** (single source of truth: `src/build_version.h`).
- Validated on Windows 10/11 x64, Intel i5-10400 (6 cores / 12 threads), 8 GB RAM,
  Intel UHD 630, no CUDA. CPU inference is the primary target; GPU backends are
  inherited from upstream and were not validated here.
- The local model set covers SD1.5 and SDXL. Upstream supports more families, but
  they require their own weights and configuration.
- The desktop GUI uses Win32 + Direct3D 11 and is Windows-only. The CLI, server and
  training core are portable CMake targets.

### Repository layout

```text
.
├── CMakeLists.txt              # top-level build
├── CONTRIBUTING.md             # contribution guide
├── CONTRIBUTORS.md             # maintainer, community and upstream credits
├── examples/
│   ├── cli/                    # CLI
│   ├── desktop/                # generation GUI
│   ├── train/                  # training GUI / CLI
│   ├── server/                 # HTTP server + embedded WebUI
│   └── common/gui/             # ImGui/D3D11 host, i18n, theme, headless self-test
├── src/                        # inference, model loading, training, .lumina
├── ggml/                       # patched GGML submodule
├── thirdparty/                 # ImGui, libwebp, libwebm, ...
├── scripts/
│   ├── build_lumina.bat        # Windows MSVC + Ninja build
│   ├── lumina_pack.py          # .lumina packer
│   └── lumina_unpack.py        # .lumina unpacker / verifier
├── resources/                  # application icon (lumina.ico / lumina-icon.png)
├── logo/                       # original logo artwork
├── assets/                     # documentation screenshots and samples
├── wikis/                      # build, training, quantization and model docs
├── Lumina-Artist-Bin/          # executables, model metadata + models (weights git-ignored)
├── build-lumina/               # CMake/Ninja intermediates (git-ignored)
└── .promo/                     # local promo project (git-ignored)
```

Executables under `Lumina-Artist-Bin/` and the `models` metadata files are tracked
by Git; model weights, `build-lumina/` and video/promo projects remain ignored by
`.gitignore`. All paths below are relative to the repository root.

### Where models must live

**Canonical location: `Lumina-Artist-Bin/models/`** (a relative path — never
hard-code a drive letter or absolute path).

```text
Lumina-Artist-Bin/
└── models/
    ├── stable-diffusion-v1-5-Q8_0.gguf.lumina              # SD1.5 base
    ├── stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina       # SDXL base
    ├── realism-*.safetensors.lumina                         # SD1.5 realism adapters
    ├── anime-*.safetensors.lumina                           # SD1.5 anime adapters
    ├── style-*.safetensors.lumina                           # SD1.5 style adapters
    ├── accel-*.safetensors.lumina                           # few-step / Lightning adapters
    ├── RealESRGAN_x4plus.pth.lumina                         # ESRGAN x4 upscaler
    ├── taesd_decoder.safetensors.lumina                     # SD1.5 TAESD
    ├── taesdxl_decoder.safetensors.lumina                   # SDXL TAESD
    ├── adapters.txt                                         # adapter prompt templates
    └── lumina_manifest.txt                                  # container / decompressed hashes
```

| File | Purpose |
|---|---|
| `stable-diffusion-v1-5-Q8_0.gguf.lumina` | SD1.5 base, about 1.6 GB; pair with `realistic-vision-lora` for photos |
| `stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina` | SDXL base, about 3.3 GB; best with a Lightning adapter |
| `realism-` / `anime-` / `style-` / `accel-*.safetensors.lumina` | 20 adapters total; the two `accel-lightning-sdxl-*` files are SDXL-only |
| `RealESRGAN_x4plus.pth.lumina` | Large-canvas upscaling; `RealESRGAN_x2` is architecture-incompatible |
| `taesd_*.lumina` / `taesdxl_*.lumina` | Optional fast VAE decoders; use TAESDXL for SDXL |
| `adapters.txt` | Trigger words, steps, CFG, sampler and descriptions |
| `lumina_manifest.txt` | Container size, container SHA-256, decompressed size and SHA-256 per `.lumina` file |

**Notes:**

- The repository does not ship weights, and `.gitignore` keeps every model file
  under `Lumina-Artist-Bin/models/` out of Git, so they are never committed or
  uploaded. Download them as described in "Where to download models" below and
  place them in that directory; each model keeps the license of its upstream page.
- `.lumina` is **lossless**. Raw `.gguf` / `.safetensors` / `.pth` files also work:
  the loader detects the file header, so no command changes are needed. The current
  local set is about **6.7 GB across 32 files**.
- Keep the original file names (`<name>.lumina` for packed files). Update
  `adapters.txt` for a new adapter or `lumina_manifest.txt` for a new container;
  GUI/WebUI discovery is automatic.
- GUI/Train switch to the executable directory and use relative `./models`, including
  when launched from the repo root. CLI/Server do **not** change directory: from the
  repo root pass `Lumina-Artist-Bin\models`; from inside `Lumina-Artist-Bin` use
  `models` or omit the option (default `./models`).
- `LUMINA_MODELS_DIR` overrides GUI/Train discovery when automatic detection fails.
- Server `--models-dir` scans recursively; LoRA discovery only accepts files whose
  names contain `lora`, `lycoris` or `adapter`; upscaler scale is inferred from
  `x2` / `x4` / `x8` in the file name.

**Adapter audit (2026-11-11):** the local set was reduced from 23 to 20 adapters.
`realism-photo-lora` was removed for severe face distortion; `style-cubism-lora`
and `style-illustration-lora` were removed because loading them crashed at the
runtime-LoRA stage. The 4-step Hyper and SDXL Lightning variants were compared
with their 8-step counterparts at 384²/768²; their quality was acceptable and
both variants were kept. See `Lumina-Artist-Bin/models/adapters.txt` for the
current templates.

### Where to download models

The repository does not ship model weights. Download them and place them in
`Lumina-Artist-Bin/models/` relative to the repository root. Model files in that
directory are ignored by `.gitignore` and are **never committed or uploaded to the
repository**. The table below lists the upstream download page and original file
name for each weight (upstream URLs were checked on 2026-12-26; if a repository is
renamed, follow its publishing page).

After downloading, rename the original file to the name in the first column and
place it in `Lumina-Artist-Bin/models/`. Raw `.gguf` / `.safetensors` / `.pth`
files work directly. You can also compress the file losslessly with
`python scripts/lumina_pack.py Lumina-Artist-Bin/models/<file-name>`, which
produces the `<file-name>.lumina` form used by the local set (`.lumina` is
appended to the file name). The loader recognises both forms. If Hugging Face is
unreachable, the matching repository on `hf-mirror.com` can be used instead.

| File name after placing it in `Lumina-Artist-Bin/models/` | Upstream download page → original file name |
|---|---|
| `stable-diffusion-v1-5-Q8_0.gguf` | ModelScope [`gpustack/stable-diffusion-v1-5-GGUF`](https://www.modelscope.cn/models/gpustack/stable-diffusion-v1-5-GGUF) → `stable-diffusion-v1-5-Q8_0.gguf` |
| `stable-diffusion-xl-base-1.0-Q4_0.gguf` | ModelScope [`gpustack/stable-diffusion-xl-base-1.0-GGUF`](https://www.modelscope.cn/models/gpustack/stable-diffusion-xl-base-1.0-GGUF) → `stable-diffusion-xl-base-1.0-Q4_0.gguf` |
| `accel-lcm-sd15-lora.safetensors` | Hugging Face [`latent-consistency/lcm-lora-sdv1-5`](https://huggingface.co/latent-consistency/lcm-lora-sdv1-5) → `pytorch_lora_weights.safetensors` |
| `accel-hyper-4step-lora.safetensors` | Hugging Face [`ByteDance/Hyper-SD`](https://huggingface.co/ByteDance/Hyper-SD) → `Hyper-SD15-4steps-lora.safetensors` |
| `accel-hyper-8step-lora.safetensors` | Hugging Face [`ByteDance/Hyper-SD`](https://huggingface.co/ByteDance/Hyper-SD) → `Hyper-SD15-8steps-CFG-lora.safetensors` |
| `accel-lightning-sdxl-4step-lora.safetensors` | ModelScope [`AI-ModelScope/SDXL-Lightning`](https://www.modelscope.cn/models/AI-ModelScope/SDXL-Lightning) → `sdxl_lightning_4step_lora.safetensors` |
| `accel-lightning-sdxl-8step-lora.safetensors` | ModelScope [`AI-ModelScope/SDXL-Lightning`](https://www.modelscope.cn/models/AI-ModelScope/SDXL-Lightning) → `sdxl_lightning_8step_lora.safetensors` |
| `realistic-vision-lora.safetensors` | Hugging Face [`FirstLast/RealisticVision-LoRA-lidrs-4`](https://huggingface.co/FirstLast/RealisticVision-LoRA-lidrs-4) → `pytorch_lora_weights.safetensors` |
| `anime-ghibli-lora.safetensors` | Hugging Face [`artificialguybr/StudioGhibli.Redmond 1.5V`](https://huggingface.co/artificialguybr/studioghibli-redmond-1-5v-studio-ghibli-lora-for-liberteredmond-sd-1-5) → `StudioGhibliRedmond-15V-LiberteRedmond-StdGBRedmAF-StudioGhibli.safetensors` |
| `anime-ghibli-iv-lora.safetensors` | Hugging Face [`osmr/stable-diffusion-v1-5-lora-iv-ghibli`](https://huggingface.co/osmr/stable-diffusion-v1-5-lora-iv-ghibli) → `pytorch_lora_weights.safetensors` |
| `anime-shinkai-lora.safetensors` | Hugging Face [`KIMCAHLLIE/shinkai-style-lora`](https://huggingface.co/KIMCAHLLIE/shinkai-style-lora) → `pytorch_lora_weights.safetensors` |
| `style-pixel-art-lora.safetensors` | Hugging Face [`artificialguybr/PixelArt.Redmond 1.5V`](https://huggingface.co/artificialguybr/pixelartredmond-1-5v-pixel-art-loras-for-sd-1-5) → `PixelArtRedmond15V-PixelArt-PIXARFK.safetensors` |
| `style-coloring-book-lora.safetensors` | Hugging Face [`artificialguybr/ColoringBook.Redmond 1.5V`](https://huggingface.co/artificialguybr/coloringbook-redmond-1-5v-coloring-book-lora-for-liberteredmond-sd-1-5) → `ColoringBookRedmond15V-LiberteRedmond-ColoringBookAF.safetensors` |
| `style-3d-render-lora.safetensors` | Hugging Face [`artificialguybr/3D.Redmond 1.5V`](https://huggingface.co/artificialguybr/3d-redmond-1-5v-3d-render-style-for-liberte-redmond-sd-1-5) → `3DRedmond15V-LiberteRedmond-3DRenderStyle-3DRenderAF.safetensors` |
| `style-storybook-lora.safetensors` | Hugging Face [`artificialguybr/Storybook.Redmond 1.5`](https://huggingface.co/artificialguybr/storybookredmond-1-5-version-storybook-kids-lora-style-for-sd-1-5) → `StoryBookRedmond15-KidsRedmAF-KidsBook.safetensors` |
| `style-cute-cartoon-lora.safetensors` | Hugging Face [`artificialguybr/CuteCartoon.Redmond 1.5V`](https://huggingface.co/artificialguybr/cutecartoon-redmond-1-5v-cute-cartoon-lora-for-liberteredmond-sd-1-5) → `CuteCartoon15V-LiberteRedmodModel-Cartoon-CuteCartoonAF.safetensors` |
| `style-watercolor-lora.safetensors` | Hugging Face [`nestor2509/watercolor-sd15-lora`](https://huggingface.co/nestor2509/watercolor-sd15-lora) → `pytorch_lora_weights.safetensors` |
| `style-sketch-lora.safetensors` | Hugging Face [`jordanhilado/sd-1-5-sketch-lora`](https://huggingface.co/jordanhilado/sd-1-5-sketch-lora) → `pytorch_lora_weights.safetensors` |
| `style-monet-oil-lora.safetensors` | Hugging Face [`J-YOON/lora-monet-sd1.5`](https://huggingface.co/J-YOON/lora-monet-sd1.5) → `pytorch_lora_weights.safetensors` |
| `style-retro-cgi-lora.safetensors` | Hugging Face [`MagiMas/retrocgi_sd15_lora`](https://huggingface.co/MagiMas/retrocgi_sd15_lora) → `retrocgi_sd15_v1.safetensors` |
| `style-cyberpunk-lora.safetensors` | Hugging Face [`mnemic/CyberpunkWorld-SD1.5-LoRA`](https://huggingface.co/mnemic/CyberpunkWorld-SD1.5-LoRA) → `CyberpunkWorld.safetensors` |
| `style-illusion-lora.safetensors` | Hugging Face [`Norod78/SD15-IllusionDiffusionPattern-LoRA`](https://huggingface.co/Norod78/SD15-IllusionDiffusionPattern-LoRA) → `SD15-IllusionDiffusionPattern-LoRA.safetensors` |
| `taesd_decoder.pth`, `taesd_encoder.pth`, `taesdxl_decoder.pth`, `taesdxl_encoder.pth` | GitHub [`madebyollin/taesd`](https://github.com/madebyollin/taesd) → the same-named `.pth` files |
| `RealESRGAN_x4plus.pth` | ModelScope [`AI-ModelScope/RealESRGAN_x4plus`](https://www.modelscope.cn/models/AI-ModelScope/RealESRGAN_x4plus) → `RealESRGAN_x4plus.pth` |

Notes:

- TAESD `.pth` files work directly. `--taesd` uses `taesd_decoder.*` for SD1.5 and
  `taesdxl_decoder.*` for SDXL. The local set also contains two decoder variants
  converted from `.pth`: `taesd_decoder.safetensors` and
  `taesdxl_decoder.safetensors` (see `HANDOVER.md` section 10.6 for the conversion).
  Both forms are stored locally as `.lumina`.
- `RealESRGAN_x2.pth` comes from ModelScope `AI-ModelScope/Real-ESRGAN`. It is
  incompatible with the current loader, does not need to be downloaded, and the
  matching `RealESRGAN_x2.pth.lumina` can be deleted.
- Model licenses are independent of this repository's AGPL-3.0 and are determined
  by each upstream page. These weights are not distributed through this Git
  repository.

### Quick start

#### 1. Build

Windows (MSVC + Ninja):

```bat
scripts\build_lumina.bat
```

The script initializes `vcvars64.bat`, configures a Release Ninja build, builds all
four targets and writes them to `Lumina-Artist-Bin\`. Build only selected targets:

```bat
scripts\build_lumina.bat build-lumina sd-cli sd-desktop sd-train sd-server
```

Requirements: Windows x64, Visual Studio with the C++ desktop workload, CMake ≥ 3.13,
Ninja and Git. The script contains a machine-specific `VCVARS` path; edit it when
building elsewhere. Equivalent manual commands:

```bat
cmake -S . -B build-lumina -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DSD_BUILD_EXAMPLES=ON -DSD_BUILD_TRAINING=ON -DSD_BUILD_DESKTOP=ON
cmake --build build-lumina --target sd-cli sd-desktop sd-train sd-server -j 6
```

`SD_BUILD_DESKTOP=ON` needs `thirdparty/imgui`; if missing, only the desktop GUI is
skipped. The executable icon comes from `resources/lumina.ico` (resource ID 101) and
is embedded automatically by CMake.

#### 2. Add models

Place weights in `Lumina-Artist-Bin\models\` as described above (create it with
`mkdir Lumina-Artist-Bin\models` if needed). Start with one base model plus
`realistic-vision-lora`, validate the workflow, then add SDXL and the other adapters.

#### 3. Desktop GUI

Double-click:

```text
Lumina-Artist-Bin\Lumina-Artist-GUI.exe
```

No arguments starts the GUI; arguments use the CLI. For training:

```text
Lumina-Artist-Bin\Lumina-Artist-Train.exe
```

#### 4. CLI generation

From the repo root (SD1.5 + realism adapter):

```bat
Lumina-Artist-Bin\Lumina-Artist-Cli.exe ^
  -m Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina ^
  --adapter Lumina-Artist-Bin\models\realistic-vision-lora.safetensors.lumina:0.7 ^
  -p "RAW photo, portrait of a beautiful woman, natural window light, sharp focus" ^
  -n "worst quality, low quality, blurry, deformed, plastic" ^
  -o out.png -W 512 -H 512 --steps 24 ^
  --sampling-method dpm++2m --cfg-scale 7 -s 1234 -t 12 --fa
```

`--adapter path:weight` can be repeated; the prompt syntax
`<lora:realistic-vision-lora:0.7>` also works with
`--lora-model-dir Lumina-Artist-Bin\models`. Run `--help` for all options.

#### 5. Server / WebUI

From the repo root:

```bat
Lumina-Artist-Bin\Lumina-Artist-Server.exe ^
  --models-dir Lumina-Artist-Bin\models ^
  --lora-model-dir Lumina-Artist-Bin\models ^
  --hires-upscalers-dir Lumina-Artist-Bin\models ^
  --listen-ip 127.0.0.1 --listen-port 35020 -t 12 --fa
```

Open `http://127.0.0.1:35020/` or `http://127.0.0.1:35020/ui`.
`-m` is an optional default model; the server loads **no model at startup** and loads
the selected checkpoint on first use. Use `GET /sdcpp/v1/capabilities` and
`GET /sdcpp/v1/models` to inspect discovery.

#### 6. LoRA training

Training has two stages: preprocess, then train. The dataset stays outside the repo:

```bat
Lumina-Artist-Bin\Lumina-Artist-Train.exe preprocess ^
  --model Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina ^
  --dataset <dataset-dir> --resolution 512

Lumina-Artist-Bin\Lumina-Artist-Train.exe train ^
  --model Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina ^
  --dataset <dataset-dir> --output out ^
  --precision fp16 --rank 16 --alpha 16 --lr 1e-4 --steps 2000 --threads 12
```

The dataset is scanned recursively for `.png/.jpg/.jpeg/.webp/.bmp`; each image uses a
same-name `.txt` caption (or a `.json` with `caption`, `prompt` or `text`). Aspect-ratio
bucketing is on by default; `--no-bucketing` forces square samples. CPU training is
slow (about 40 s/step at 256×256, 6 threads on the test machine), so validate with a
small resolution and a few steps first. See [`wikis/training.md`](wikis/training.md)
and [`wikis/training_dataset_gui.md`](wikis/training_dataset_gui.md).

### Low-memory mode (8 GB)

Measured peak RSS on the 8 GB test machine, one image, batch 1, with `--fa`:

| Scenario | Resolution / steps | Peak |
|---|---|---:|
| SD1.5 + normal VAE | 512² / 16 | ≈ 5.0 GB |
| SD1.5 + `--taesd taesd_decoder.safetensors.lumina` | 512² / 16 | ≈ 3.9 GB |
| SDXL + Lightning + `--taesd taesdxl_decoder.safetensors.lumina` | 768² / 4–8 | ≈ 4.6–5.4 GB |

`--taesd` substantially lowers decoder memory and is usually faster, but it changes
fine details; regenerate with the normal VAE before final output. Add
`--vae-tiling --vae-relative-tile-size 2` only if the process still runs out of
memory (it is slower). The GUI model card now exposes both switches; the CLI and Server/WebUI use the
same underlying options (`--taesd` and `--vae-tiling --vae-relative-tile-size 2`).
Peak values vary with image size, model, thread count and system memory
pressure; the table is an order-of-magnitude guide.

### The `.lumina` lossless container

`.lumina` changes only the storage encoding, never the weights. Packing and unpacking
need Python 3 + NumPy:

```bat
python scripts\lumina_pack.py Lumina-Artist-Bin\models\my-model.safetensors
python scripts\lumina_unpack.py unpack Lumina-Artist-Bin\models\my-model.safetensors.lumina restored.safetensors
python scripts\lumina_unpack.py verify Lumina-Artist-Bin\models\my-model.safetensors.lumina
```

Packing keeps the original and writes `<original-name>.lumina`. Compare the restored
file with `decompressed_sha256` in `Lumina-Artist-Bin\models\lumina_manifest.txt`.
GGUF/safetensors containers decompress directly into memory; `.pth` uses `%TEMP%`.

### Self-test and verification

```bat
Lumina-Artist-Bin\Lumina-Artist-GUI.exe --self-test
Lumina-Artist-Bin\Lumina-Artist-Train.exe --self-test
Lumina-Artist-Bin\Lumina-Artist-Cli.exe --version
Lumina-Artist-Bin\Lumina-Artist-Server.exe --version
```

Self-test does not create a window or a GPU device, so it is safe for remote and
low-memory environments. Once the server is running, query
`/sdcpp/v1/capabilities` to check the discovered model/adapter counts.

### Known limitations

- CPU inference and training are slow; on 8 GB RAM, control resolution, steps and the
  number of resident models.
- Local validation focuses on SD1.5 and SDXL; other model families need their own
  weights and compatibility checks.
- `--fa` slightly changes numerical results; do not enable it when reproducing old
  images exactly.
- Use `--vae-tiling` only when running out of memory; prefer SDXL/ESRGAN routes for
  large canvases.
- `RealESRGAN_x2` is architecture-incompatible; use `RealESRGAN_x4plus`.
- The desktop GUI is Windows-only; CLI/server can be built with CMake on other platforms.
- Weights, generated outputs, the promo video and the `.promo` video project are not
  tracked; model licenses are independent of this repository.

### Third-party libraries

The desktop UI is built with **Dear ImGui** and **Direct3D 11**; inference and
training are based on **stable-diffusion.cpp** and **ggml**. The main bundled
components are:

| Component | Purpose | License |
|---|---|---|
| Dear ImGui 1.90.9 | Desktop UI (Win32 / DX11 backends) | MIT |
| Direct3D 11 | Windows graphics API / renderer | Microsoft Windows SDK (system component) |
| stable-diffusion.cpp | Diffusion inference / training base | MIT |
| ggml | Tensor math and CPU backend | MIT |
| libwebp | WebP image I/O | BSD-3-Clause |
| libwebm | WebM video output | BSD-3-Clause |
| cpp-httplib | HTTP server | MIT |
| nlohmann/json | JSON parsing | MIT |
| stb_image / stb_image_write / stb_image_resize | Image I/O and resizing | MIT or Public Domain |
| miniz | DEFLATE / zlib subset | Public Domain / Unlicense |
| kuba--/zip | ZIP read/write | MIT |
| Oniguruma | Regular expressions / tokenizer | BSD-2-Clause |
| utf8proc | Unicode normalization | MIT + Unicode Data License |
| darts-clone | Tokenizer trie | BSD-3-Clause |

Full license texts are in [`thirdparty/README.md`](thirdparty/README.md), the
respective subdirectories and the root [`LICENSE`](LICENSE). `Direct3D 11` is a system API from the Windows SDK,
not a separate library distributed with this repository.

### Maintainer and support

Lumina-Artist is founded and maintained by **Happy-380**. The related
[Lumina-Engine](https://github.com/Happy-380/Lumina-Engine) project is the same
maintainer's LLM inference / compression / training engine, licensed under
AGPL-3.0. It is a separate codebase; this repository is also licensed under AGPL-3.0.

- GitHub: [github.com/Happy-380](https://github.com/Happy-380)
- Updates / videos: [Bilibili](https://space.bilibili.com/3546376302496335)
- Donate / support: [Afdian](https://afdian.com/a/lumi_380)

If this project saves you time, you can support its continued maintenance on
Afdian. Support goes toward testing more CPU / memory configurations, longer
regression runs, upstream updates and documentation. Donations are completely
voluntary; they do not change the AGPL-3.0 license or unlock extra features.

### Documentation and license

- User guide: [`使用指南.md`](使用指南.md)
- Backend / models / measurements: [`HANDOVER.md`](HANDOVER.md)
- Desktop GUI notes: [`HANDOVER_GUI.md`](HANDOVER_GUI.md)
- Build notes: [`wikis/build.md`](wikis/build.md)
- Training: [`wikis/training.md`](wikis/training.md)
- `.lumina`: [`wikis/lumina_compression.md`](wikis/lumina_compression.md)
- Server API: [`examples/server/README.md`](examples/server/README.md), [`examples/server/api.md`](examples/server/api.md)
- Contributing: [`CONTRIBUTING.md`](CONTRIBUTING.md)
- Contributors and upstream thanks: [`CONTRIBUTORS.md`](CONTRIBUTORS.md)

Code is licensed under GNU AGPL-3.0; see [`LICENSE`](LICENSE). Upstream:
[leejet/stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp).
Models, datasets and third-party components keep their own licenses.
