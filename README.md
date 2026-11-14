# Lumina-Artist（预告版）

<p align="center">
  <img src="https://github.com/user-attachments/assets/a3cd17ff-2428-4433-b738-c6273b65a563" width="120" alt="Lumina-Artist icon" />
</p>

<p align="center">
  <strong>以 CPU 为先的 stable-diffusion.cpp 发行版：桌面 UI、LoRA 训练、WebUI 与无损模型容器。</strong><br />
  <strong>A CPU-first stable-diffusion.cpp distribution with desktop UI, LoRA training, WebUI and a lossless model container.</strong>
</p>

<p align="center">
  <a href="#中文">中文</a> · <a href="#english">English</a>
</p>

> ⚠️ **预发布 / Pre-release**
> 这是一个**预告页面**，正式版本尚未发布。仓库目前不包含可直接运行的发行包或模型权重；
> 请以本页信息为预览，正式发布后会在此更新。当前开发构建为 **Build 13**。
>
> This is a **teaser page**. The project has **not been officially released yet**. The
> repository does not ship runnable distributions or model weights at this time; the
> content below is a preview and will be updated on release. Current development
> build: **Build 13**.

---

## 中文

### 这是什么

Lumina-Artist 是基于 [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp)
的定制发行版，面向 **Windows x64、纯 CPU、8 GB 内存、无独立显卡** 的环境。核心推理与训练
都在 C/C++ 进程内完成，**推理不需要 Python 运行时**。

目标很朴素：让一台普通办公机也能稳定地出图、训 LoRA、跑本地服务。

### 四个程序

| 可执行文件 | 用途 |
|---|---|
| `Lumina-Artist-GUI.exe` | 生成 / 压缩 / 适配器 / 图生图桌面 GUI |
| `Lumina-Artist-Train.exe` | LoRA 训练 GUI + 训练 CLI |
| `Lumina-Artist-Cli.exe` | 命令行推理 / 转换 / 超分 |
| `Lumina-Artist-Server.exe` | HTTP 服务 + 内嵌 WebUI |

### 亮点（预告）

- **CPU 优先**：SD1.5（Q8_0）与 SDXL（Q4_0）推理，VAE / ESRGAN / TAESD 可选。
- **20 个适配器**：18 个 SD1.5 LoRA + 2 个 SDXL Lightning，可按权重叠加，
  附中英双语触发词与推荐参数。
- **桌面 GUI**：Dear ImGui + D3D11，三列布局、中英界面、深浅色主题、进度显示、
  模型下拉、适配器卡片、图生图、压缩工具。
- **训练 GUI**：Train / Dataset / Config / About 分区，预处理缓存、宽高比分桶、
  高分辨率辅助、训练后导出 / 合并。
- **内嵌 WebUI**：Server 在 `/` 与 `/ui` 提供单文件网页界面，无需 pnpm；
  支持按需加载、LRU 驻留、异步任务与实时预览。
- **兼容 API**：原生 `/sdcpp/v1/...`，并兼容 OpenAI `/v1/images/...` 与
  A1111 `/sdapi/v1/...` 常用接口，默认端口 **35020**。
- **无损 `.lumina` 容器**：可逆字节重排 + DEFLATE，不量化、不剪枝，按魔数自动识别。
- **低内存路线**：大画布先低分辨率生成再 Real-ESRGAN 放大；仅在 OOM 时才建议 VAE tiling。

### 验证环境

- Windows 10/11 x64，Intel i5-10400（6 核 12 线程），8 GB RAM，Intel UHD 630，无 CUDA。
- CPU 推理是主要目标；GPU 后端属于上游能力，未在本机验证。
- 桌面 GUI 依赖 Win32 + Direct3D 11，仅限 Windows；CLI / Server / 训练核心可移植。

### 关于模型

**仓库不附带模型权重。** 正式发布时，模型将统一放在 `Lumina-Artist-Bin/models/`
（相对路径，不写死绝对路径）。所需文件大致包括：

- SD1.5 与 SDXL 底模（`.gguf.lumina`）
- `realism-` / `anime-` / `style-` / `accel-*.safetensors.lumina` 适配器
- `RealESRGAN_x4plus.pth.lumina`、`taesd_*.lumina` / `taesdxl_*.lumina`
- `adapters.txt` 与 `lumina_manifest.txt`

模型许可证以各自原发布页为准；`.lumina` 为无损容器，原始 `.gguf` / `.safetensors` /
`.pth` 也可直接使用。

### 发布计划（暂定）

- [x] 四目标构建（GUI / Train / CLI / Server）
- [x] `.lumina` 无损容器与打包 / 校验脚本
- [x] 20 个适配器审计与提示词模板
- [x] 无窗口 `--self-test`（CI / 远程验证）
- [ ] 正式发行包与校验清单
- [ ] 完整文档（使用指南、HANDOVER、专题 wiki）
- [ ] 公开示例输出与性能记录

具体时间以仓库更新为准。

### 关注与支持

- GitHub：[github.com/Happy-380](https://github.com/Happy-380)
- 相关项目：[Lumina-Engine](https://github.com/Happy-380/Lumina-Engine)（独立项目，AGPL-3.0）
- 更新 / 视频：[Bilibili](https://space.bilibili.com/3546376302496335)
- 捐赠 / 支持：[爱发电](https://afdian.com/a/lumi_380)

如果这个方向对你有用，欢迎关注项目动态；赞助完全自愿，不影响开源许可，也不解锁额外功能。

### 许可证

代码采用 **MIT License**，上游为
[leejet/stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp)。
模型、数据集和第三方组件许可证由各自发布者决定。

---

## English

### What this is

Lumina-Artist is a customized distribution of
[stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) aimed at
**Windows x64, CPU-only, 8 GB RAM** machines with no discrete GPU. Inference and
training run in-process in C/C++; **no Python runtime is needed for inference**.

The goal is simple: let an ordinary office PC generate images, train LoRAs and run
a local service reliably.

### Four programs

| Binary | Purpose |
|---|---|
| `Lumina-Artist-GUI.exe` | Generation / compression / adapters / img2img desktop UI |
| `Lumina-Artist-Train.exe` | LoRA training GUI + training CLI |
| `Lumina-Artist-Cli.exe` | Command-line inference / conversion / upscaling |
| `Lumina-Artist-Server.exe` | HTTP server + embedded WebUI |

### Highlights (preview)

- **CPU first**: SD1.5 (Q8_0) and SDXL (Q4_0) inference; optional VAE, ESRGAN and TAESD.
- **20 adapters**: 18 SD1.5 LoRAs + 2 SDXL Lightning LoRAs, stackable with
  per-adapter weights; bilingual trigger words and recommended parameters.
- **Desktop GUI**: Dear ImGui + D3D11, three-column layout, Chinese/English UI,
  light/dark theme, progress, model picker, adapter cards, img2img and a
  compression tool.
- **Training GUI**: Train / Dataset / Config / About sections, preprocessing cache,
  aspect-ratio bucketing, high-resolution aids and export/merge after training.
- **Embedded WebUI**: served at `/` and `/ui`; works without pnpm. On-demand model
  loading, LRU residency, async jobs and live previews.
- **Compatible APIs**: native `/sdcpp/v1/...`, plus OpenAI `/v1/images/...` and
  A1111 `/sdapi/v1/...` endpoints. Default port: **35020**.
- **Lossless `.lumina` container**: reversible byte transforms + DEFLATE, no
  quantization or pruning; detected by magic.
- **Low-memory routes**: low-resolution generation + Real-ESRGAN upscaling;
  enable VAE tiling only when needed.

### Validated environment

- Windows 10/11 x64, Intel i5-10400 (6 cores / 12 threads), 8 GB RAM,
  Intel UHD 630, no CUDA.
- CPU inference is the primary target; GPU backends are inherited from upstream
  and were not validated here.
- The desktop GUI uses Win32 + Direct3D 11 and is Windows-only; the CLI, server and
  training core are portable CMake targets.

### About models

**Model weights are not included in the repository.** On release, weights will live
in the canonical `Lumina-Artist-Bin/models/` directory (a relative path — never
hard-code an absolute path). Expected files include SD1.5 / SDXL base models
(`.gguf.lumina`), `realism-` / `anime-` / `style-` / `accel-*.safetensors.lumina`
adapters, `RealESRGAN_x4plus.pth.lumina`, `taesd_*.lumina` / `taesdxl_*.lumina`,
plus `adapters.txt` and `lumina_manifest.txt`.

Each model keeps its own license. `.lumina` is lossless; raw `.gguf` / `.safetensors`
/ `.pth` files also work directly.

### Roadmap (tentative)

- [x] Four-target build (GUI / Train / CLI / Server)
- [x] `.lumina` lossless container with pack/verify scripts
- [x] 20-adapter audit and prompt templates
- [x] Headless `--self-test` (CI / remote verification)
- [ ] Official release packages and checksums
- [ ] Full documentation (user guide, HANDOVER, topic wikis)
- [ ] Public sample outputs and performance notes

Dates are subject to change; follow the repository for updates.

### Follow and support

- GitHub: [github.com/Happy-380](https://github.com/Happy-380)
- Related project: [Lumina-Engine](https://github.com/Happy-380/Lumina-Engine) (separate, AGPL-3.0)
- Updates / videos: [Bilibili](https://space.bilibili.com/3546376302496335)
- Donate / support: [Afdian](https://afdian.com/a/lumi_380)

Support is completely voluntary; it does not change the open-source license or
unlock extra features.

### License

Code is **MIT-licensed**; upstream is
[leejet/stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp).
Models, datasets and third-party components keep their own licenses.
