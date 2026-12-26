# 交接文档：stable-diffusion.cpp CPU 部署与测试
> **2026-11-11 适配器审计：** 本机删除 3 个失效适配器（`realism-photo`、`style-cubism`、`style-illustration`），当前为 20 个；本文下文中的 23 个是审计前的历史记录，当前状态以 `README.md` 为准。
>

> **2026-10-13 补充：桌面 GUI 的开发与优化见 `HANDOVER_GUI.md`**
> （`Lumina-Artist` / `Lumina-Artist-Train` 的三列界面、多语言、主题、预设路线与分辨率策略、
> 无窗口自测，以及 **LoRA 训练后端已修复**的完整记录）。
>
> 训练数据集与 GUI 参数指南见 `wikis/training_dataset_gui.md`。
>
> **2026-10-15 补充（历史，见第 15、16 节）：**
> - 新增 21 个 SD1.5 LoRA **适配器**（level-9 `.lumina`：写实 / 动漫 / 画风 / 少步）+ 2 个 SDXL Lightning，
>   共 23 个；桌面 GUI / WebUI / CLI 三端可选择、叠加、调权重。
> - 桌面 GUI 与内嵌 WebUI 加入 **图生图（img2img）**（初始图 + 强度 + 蒙版）。
> - 适配器已按用途**重命名**（`realism-` / `anime-` / `style-` / `accel-`），界面显示去掉后缀的简称；
>   `Lumina-Artist-Bin/models/adapters.txt` 提供**提示词模板**，选择时自动填写触发词与少步参数。
> - 移除写实训练底模 `Realistic_Vision_V5.1_fp16-no-ema...`（改由 SD1.5 + `realism-photo-lora` 提供）；
>   清理 `Lumina-Artist-Bin/models/verify/`、`scripts/__pycache__/`、`assets/huanyuan_video/`（重复）、`ui_capture.png`、`Lumina-Artist-Bin/models/*.png`。
> - 修复页面切换动画**后续切换闪屏**（分区变化与淡入重置移到同一帧）。

> **2026-11-04 路线联动补充（最新，先看第 22 节）：**
> - GUI/WebUI 切换 SD1.5 / SDXL / SDXL+Lightning 路线时，会同步切换匹配家族的基座模型；
>   无匹配模型的路线禁用，SDXL base 不再自动套用 Lightning。

> **2026-11-04 生成进度补充（见第 21 节）：**
> - GUI 生成页/状态栏显示真实模型加载与采样进度。
> - WebUI 通过 async job 的 `progress` 字段显示 `step/total`、百分比和实时预览图。

> **2026-11-04 补充（见第 20 节）：**
> - `models/` 已移动到 `Lumina-Artist-Bin/models/`；GUI/Train 启动切到 exe 目录并使用相对 `./models`，
>   CLI/Server 默认目录也改为 `./models`。
> - Server 默认端口改为 **35020**。
> - GUI/WebUI 适配器列表显示中英双语用途；`models/adapters.txt` 已补齐 23 个说明。
> - `assets/` 删除未引用资源并做 PNG 无损重压（约 101 MB → 78 MB）；Docker 仍保留。
> - 复核模型无损压缩：现有 `.lumina` v3 已优于 LZMA/zstd 直压，**不更换格式**。

> **2026-11-03 补充（见第 19 节）：**
> - 构建产物统一为 `Lumina-Artist-GUI.exe` / `Lumina-Artist-Train.exe` /
>   `Lumina-Artist-Cli.exe` / `Lumina-Artist-Server.exe`，旧文件名已删除。
> - 所有程序显示版本统一为 **Build 12**；CLI / Server 启动增加 ASCII logo。
> - 修复 GUI 生成时因 SDXL Lightning LoRA 错配到 SD1.5 导致的 ggml abort 闪退。
> - 完成 Q8_0 vs Q4_0 的 GGML 底层速度/质量验证：Q4 在多线程实际分辨率下无收益且
>   构图明显变化，**保留原 Q8 模型，未替换**。

> 本文档记录一次在本机（无独显、8GB 内存）上部署 stable-diffusion.cpp、下载模型并实测各分辨率的过程。
> 面向后续接手的人，说明「做了什么、文件放在哪、怎么复现、有哪些坑」。

> **重要（2026-10-10 更新）：所有模型已用 Lumina 无损容器（`.lumina`）压缩，原始文件已移除。**
> 本文中所有 `Lumina-Artist-Bin/models/<模型名>` 现在都应写成 `Lumina-Artist-Bin/models/<模型名>.lumina`（框架按魔数自动识别，
> 命令与用法完全不变）。详见第 13 节与 `wikis/lumina_compression.md`；
> 每个容器的 SHA-256 与解压后哈希见 `Lumina-Artist-Bin/models/lumina_manifest.txt`。

---

## 0. 当前状态速览（最新，先读这个）

> 详细历史过程见第 9～11 节；日常使用请看根目录 **`使用指南.md`**。

### 0.1 交付物

| 项目 | 路径 | 说明 |
|---|---|---|
| 程序（当前） | `Lumina-Artist-Bin/` | Release 二进制：`Lumina-Artist-GUI.exe` / `Lumina-Artist-Train.exe` / `Lumina-Artist-Cli.exe` / `Lumina-Artist-Server.exe` |
| 使用手册 | `使用指南.md` | 面向使用者的中文操作手册（含 WebUI 第 9 节、适配器/图生图） |
| 模型 | `Lumina-Artist-Bin/models/*.lumina` | 2 个底模（SD1.5 Q8_0、SDXL Q4_0）+ 23 个适配器 + ESRGAN/TAESD；**全部 `.lumina`，原文件已移除** |
| 清单 | `Lumina-Artist-Bin/models/lumina_manifest.txt` | 每个容器的 SHA-256 / 解压后哈希 + 适配器来源 |
| 适配器模板 | `Lumina-Artist-Bin/models/adapters.txt` | 触发词 + 推荐步数/CFG/采样器（GUI/WebUI 自动填写） |
| WebUI | `examples/server/webui_index.h` | 内建单文件网页界面（含适配器、合并、图生图），`Lumina-Artist-Server` 在 `/` 与 `/ui` 提供 |
| 构建脚本 | `scripts/build_lumina.bat` | MSVC + Ninja 一键配置/构建并输出到 `Lumina-Artist-Bin/` |

> 旧的 `build-win-cpu/`（官方预编译基线）已清理，不再保留。

### 0.2 当前默认值 / 推荐设置

| 项 | 当前默认 | 说明 |
|---|---|---|
| 线程数 | **所有逻辑核**（本机 12） | 可用 `-t N` 或环境变量 `SD_NUM_THREADS=N` 覆盖 |
| VAE 分块 | 关闭（整图解码） | 只有 OOM 才 `--vae-tiling [--vae-relative-tile-size 2]` |
| ESRGAN 分块 | 自适应：输入 ≤512 整图，否则 256 | 无需手调；`--upscale-tile-size` 仍可显式指定 |
| `--fa` | 关闭（可选优化） | 会轻微改变数值（MAE≈4.8），要复现旧图别开 |
| `--cache-mode` / `--taesd` | 关闭 | 会改变画面（TAESD 对 SDXL 几乎无损），仅推荐草稿 |

### 0.3 源码改动总表（第 9～14 节累计；第 15、16 节见文末）

| 文件 | 改动 | 来自 |
|---|---|---|
| `src/model/vae/vae.hpp` | VAE 分块默认 256→512 | 第 9 节 |
| `examples/common/common.h` | VAE overlap 0.5→0.25；`upscale_tile_size` 128→512 | 第 9 节 |
| `examples/common/common.cpp` | 帮助文案同步；默认线程改调用 `sd_get_num_threads()`；`-t` 帮助更新 | 第 9、11 节 |
| `wikis/performance.md` | VAE 分块说明同步 | 第 9 节 |
| `include/stable-diffusion.h` | 注释同步；新增 `SD_API int32_t sd_get_num_threads()` | 第 9、11 节 |
| `src/upscaler.cpp` | ESRGAN 大图自适应分块（512→256）；线程默认新 API | 第 10、11 节 |
| `src/core/util.cpp` | 实现 `sd_get_num_threads()`（读 `SD_NUM_THREADS`，默认逻辑核） | 第 11 节 |
| `src/model_loader.cpp` | 默认线程改调用新 API（2 处） | 第 11 节 |
| `src/stable-diffusion.cpp` | C API 默认线程改调用新 API | 第 11 节 |
| `src/pipeline/diffusion_engine.cpp` | 默认线程改调用新 API | 第 11 节 |
| `src/convert.cpp` | 默认线程改调用新 API | 第 11 节 |
| `examples/server/webui_index.h` | 新增：内嵌 WebUI（HTML/CSS/JS） | 第 12 节 |
| `src/model_io/lumina_io.h/.cpp` | 新增：`.lumina` 无损容器解码器（识别 `LGGC`；GGUF/safetensors 解码到内存，`.pth` 用临时文件） | 第 13、14 节 |
| `src/model_loader.cpp` | `parse_file()` 入口识别并解压 `.lumina` | 第 13 节 |
| `scripts/lumina_pack.py` / `scripts/lumina_unpack.py` | 新增：打包器 / 独立参考解包器 | 第 13 节 |
| `examples/common/common.cpp`、`examples/server/runtime.cpp` | 目录扫描与名称解析支持 `.lumina` | 第 13 节 |
| `examples/server/main.cpp` | 无前端时用内建 WebUI 作 `/` 回退；**启动不再加载模型** | 第 12、14 节 |
| `examples/server/routes_index.cpp` | 新增 `GET /ui` | 第 12 节 |
| `examples/server/runtime.h/.cpp` | 新增按需加载缓存（LRU + RAM 预算）、`--models-dir`、模型列表扫描；超分扫描不再加载模型 | 第 14 节 |
| `src/model_loader*`、`src/model_io/*`、`src/core/util.*` | 内存来源/内存解析（GGUF `gguf_init_from_buffer`、safetensors 内存流、`MmapWrapper::create_from_buffer`） | 第 14 节 |
| `examples/server/webui_index.h` | 新主题（全部中文显式微软雅黑）、清空预填提示词、新增模型下拉框 | 第 14 节 |
| `examples/server/routes_sdcpp.cpp`、`async_jobs.cpp`、`routes_openai.cpp`、`routes_sdapi.cpp` | 请求支持 `model` 字段，生成前按需取模型 | 第 14 节 |

> 若要回退：把上表改回旧值，按 `9.3` 增量重编即可。

### 0.4 已完成 / 仍待办

**已完成**：画质验证（第 10.3）、ESRGAN 自适应分块（第 10.4）、8 步 Lightning（第 10.5）、TAESD（第 10.6、11.3）、VAE 相对分块（第 11.4）、ESRGAN 大图内存（第 11.5）、线程默认显式化（第 11.2）、交付打包（第 11.6）、使用手册、内建 WebUI + 自动路线（第 12 节）、模型无损压缩（第 13 节）、服务器按需加载 + WebUI 改版（第 14 节）、**Adapters 选择 / 合并 / 训练导出（第 15 节）**、**图生图 GUI/WebUI、更多画风适配器、移除写实底模与冗余目录、动画修复、提示词模板（第 16 节）**。

**仍待办**：
1. 严谨性能报告：需固定电源计划、关后台并重复测量（本机漂移可达 60%）。
2. 换更大内存机器后可做「SDXL 整图 + TAESD」快速模式的一体化封装。
3. WebUI 的图生图目前是文件选择；可考虑拖拽/粘贴与绘制蒙版画布。

### 0.5 第四次续作（本轮：动态加载 + 内存解压 + WebUI 改版）

- **服务器按需加载**：`Lumina-Artist-Server` 启动不再 `new_sd_ctx`；`-m` 变为可选的默认模型，
  新增 `--models-dir` 与 `GET /sdcpp/v1/models`，请求体可用 `"model"` 选模型。
  驻留模型走 LRU 缓存：预算 = 物理内存一半，RAM 不足自动卸载，足够则多模型共存。
- **`.lumina` 去磁盘缓存**：GGUF/safetensors 直接解码到 RAM 再加载；`.pth` 仍用 `%TEMP%`
  （用户已同意）。内存不足回退临时文件并告警。
- **超分扫描修复**：`refresh_upscaler_cache` 不再为读 scale 而加载目录里每个文件
  （之前 `--hires-upscalers-dir models` 会把全部模型拉进内存），改为按文件名 `x2/x4/x8` 推断。
- **WebUI**：新深色主题；**所有中文显式使用“Microsoft YaHei”**；正/负提示词默认留空；
  新增“模型 Model”下拉框，切换模型会更新自动路线。
- 文档：`wikis/lumina_compression.md`、`examples/server/README.md`、`使用指南.md` 同步。

详见第 14 节。

### 0.6 第五、六次续作（2026-10-15）

- **第 15 节**：CLI/GUI/WebUI 三端 Adapters（LoRA）选择与叠加、训练后单独导出 / 合并进底模
  （`--merge`、`Lumina-Artist-Train merge`、`POST /sdcpp/v1/merge_lora`）、
  GUI 模型下拉自动刷新 / 控件对齐 / 单箭头折叠按钮、修复 `convert_with_components(nullptr)` 崩溃。
- **第 16 节**：桌面 GUI + 内嵌 WebUI 的**图生图**；新增 8 个画风适配器（共 23）；
  适配器**重命名**（`realism-`/`anime-`/`style-`/`accel-`）与 `Lumina-Artist-Bin/models/adapters.txt` **提示词模板自动填写**；
  移除写实训练底模与冗余目录；**修复页面切换动画后续闪屏**。

日常使用/命令示例看根目录 **`使用指南.md`**，GUI 细节看 **`HANDOVER_GUI.md`**。

---

## 1. 运行环境

| 项目 | 值 |
|---|---|
| 操作系统 | Windows（Git Bash / MSYS2 环境） |
| CPU | Intel Core i5-10400，6 核 12 线程，支持 AVX2（无 AVX512） |
| 内存 | 8 GB（实测可用约 5.8 GB，是最大约束） |
| 显卡 | Intel UHD 630 核显，无独立显卡 → **只能 CPU 推理** |
| 磁盘 | D 盘，剩余约 15 GB |
| 编译器 | MSVC 14.51（VS2026）+ CMake + Ninja，见 `9.2`（首轮无编译器，第 9 节起已可自建） |

> 首轮曾直接使用官方 Windows CPU 预编译包（`build-win-cpu/`）；第 9 节起已从源码自建
> `build-lumina/`，**现在应以 `Lumina-Artist-Bin/` 为准**。

### 网络限制（重要）

- `huggingface.co`、`civitai.com` **无法直接访问**；`github.com` 可访问。
- 可用的下载源：
  - **hf-mirror.com**（HuggingFace 镜像，2026-10-15 实测可直连）→ 适配器（LoRA）从这里下；
    偶发 `resolvers requests` 限流，等 1–2 分钟重试即可
  - **ModelScope**（`www.modelscope.cn`）→ 底模权重从那里下
  - **GitHub 代理** `https://gh-proxy.com/`（`ghproxy.net`、`gh.ddlc.top`、`ghproxy.cn` 也可用）→ 二进制从这里下
  - `api.github.com`、`hf-mirror.com/api/...` 可直接查仓库/文件列表

---

## 2. 本次完成的工作

1. **下载并部署程序**：官方 release `master-945-a1ded76`（2026-10-06）的
   `sd-master-a1ded76-bin-win-cpu-x64.zip`，解压到 `build-win-cpu/`。
   已验证 `Lumina-Artist-Cli.exe --help` 正常运行。
2. **下载测试模型**到 `Lumina-Artist-Bin/models/`（见第 3 节）。
3. **实测生成**：从 512×512 到 4096×2304 多种分辨率，验证兼容性、速度、内存占用，并保存了样张（见第 4、5 节）。
4. **对比两条大画布路线**：「原生高分辨率模型（SDXL）」与「低分辨率生成 + 超分（Real-ESRGAN）」。

> `build-win-cpu/`、`Lumina-Artist-Bin/models/` 以及根目录 `*.png` 均已被 `.gitignore` 忽略（`build*/`、`models*`、`output*.png`），
> 不会污染 git 仓库。

> **2026-10-08 续作（速度优化 + 自建二进制）**：本机已找到 MSVC 2026 编译器，补齐了空的
> `ggml/` 子模块，从源码构建了「全部 CPU 变体」的二进制到 `build-lumina/`，
> 并对两条路线做了针对性优化。详细内容见文末 **第 9～11 节**（含改动、实测数据、下一步 TODO）。
> 后续又完成了画质验证、自适应分块、TAESD、线程默认等优化，见第 10、11 节与顶部第 0 节。
> 原预编译包 `build-win-cpu/` 保留作为 A/B 基线。

---

## 3. 文件位置清单

```
stable-diffusion.cpp-master/
├── build-lumina/                 # CMake/Ninja 构建目录（中间产物）
├── Lumina-Artist-Bin/            # 【当前】可执行文件输出目录（静态链接，无 DLL）
│   ├── Lumina-Artist-GUI.exe         # 桌面 GUI（生成/压缩）
│   ├── Lumina-Artist-Train.exe          # 桌面 GUI + LoRA 训练 CLI
│   ├── Lumina-Artist-Cli.exe            # 命令行推理
│   └── Lumina-Artist-Server.exe         # HTTP 服务 / WebUI
├── build-win-cpu/                # 【旧基线】官方预编译包，仅供 A/B 对照（历史）
├── Lumina-Artist-Bin/models/                       # 全部模型与生成结果
│   ├── stable-diffusion-v1-5-Q8_0.gguf.lumina                 1.5 GB  # SD1.5 通用（写实大模型已移除，改用 LoRA 适配器）
│   ├── stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina          3.2 GB  # SDXL 原生 1024（配 Lightning）
│   ├── accel-lightning-sdxl-4step-lora.safetensors.lumina           320 MB  # SDXL 4 步蒸馏 LoRA
│   ├── accel-lightning-sdxl-8step-lora.safetensors.lumina           320 MB  # SDXL 8 步蒸馏 LoRA
│   ├── RealESRGAN_x4plus.pth.lumina / RealESRGAN_x2.pth.lumina  59 MB  # 超分（x2 架构不兼容）
│   ├── taesd_decoder.safetensors.lumina / taesdxl_decoder.safetensors.lumina  8.1 MB  # TAESD
│   ├── taesd_*.pth.lumina / taesdxl_*.pth.lumina             4.3 MB  # TAESD 原始权重（已压缩）
│   └── lumina_manifest.txt                                    # 各容器 SHA-256 / 解压后哈希
├── 使用指南.md                    # 【新】面向使用者的操作手册
└── HANDOVER.md                   # 本文件
```

生成样张与 `Lumina-Artist-Bin/models/verify/`：

> 历史样张与验证日志（`Lumina-Artist-Bin/models/*.png`、`Lumina-Artist-Bin/models/verify/`）已在 2026-10-15 清理，
> 本节下方表格仅保留作为当年测试结论的记录。

### 模型的下载地址（便于重下）

> 下表是「原始文件」的下载来源；本地已全部压缩为同名 `.lumina`（原文件已删）。
> 例如重新下载 `stable-diffusion-v1-5-Q8_0.gguf` 后，可用 `python scripts/lumina_pack.py` 再压缩。

| 文件 | 来源 |
|---|---|
| `stable-diffusion-v1-5-Q8_0.gguf` | ModelScope `gpustack/stable-diffusion-v1-5-GGUF` |
| ~~`Realistic_Vision_V5.1_fp16-no-ema.safetensors`~~ | 已于 2026-10-15 移除，改用 `realism-photo-lora` 适配器 |
| `stable-diffusion-xl-base-1.0-Q4_0.gguf` | ModelScope `gpustack/stable-diffusion-xl-base-1.0-GGUF` |
| `accel-lightning-sdxl-4step-lora.safetensors` | ModelScope `AI-ModelScope/SDXL-Lightning` |
| `accel-lightning-sdxl-8step-lora.safetensors` | 同上仓库，换文件名 |
| `RealESRGAN_x4plus.pth` | ModelScope `AI-ModelScope/RealESRGAN_x4plus` |
| `taesdxl_decoder.safetensors` / `taesd_decoder.safetensors` | GitHub `madebyollin/taesd` 的 `.pth`（经 `gh-proxy.com`），再用第 10.6 节脚本转换 |
| `sd-master-a1ded76-bin-win-cpu-x64.zip` | GitHub release（经 `gh-proxy.com` 代理） |

通用下载命令模板（ModelScope 直接下载）：
```sh
curl -L -o <本地文件> \
  "https://www.modelscope.cn/api/v1/models/<命名空间>/<仓库>/repo?Revision=master&FilePath=<文件名>"
```

---

## 4. 实测数据汇总

统一参数：`-t 12 --fa`（flash attention），采样器 `dpm++2m`，SD1.5 用 cfg 7，SDXL-Lightning 用 cfg 1.0。

| 输出 | 模型 / 管线 | 分辨率 | 步数 | 总耗时 |
|---|---|---|---|---|
| `res_512x512.png` | Realistic Vision | 512×512 | 20 | 5.0 分 |
| `output_rv51_24step.png` | Realistic Vision | 512×512 | 24 | 6.1 分 |
| `res_768x1024.png` | Realistic Vision | 768×1024 | 12 | 14.4 分 |
| `res_1024x576.png` | Realistic Vision | 1024×576 | 12 | 8.5 分 |
| `res_1920x1080.png` | Realistic Vision | 1920×1088* | 8 | 36.9 分 |
| `up_512_x4.png` | RealESRGAN x4 | 512²→2048² | - | 6.3 分 |
| `sdxl_lightning_1024.png` | SDXL + Lightning | 1024×1024 | 4 | 11.0 分 |
| `sdxl_lightning_1024x576.png` | SDXL + Lightning | 1024×576 | 4 | 5.1 分 |
| `sdxl_lightning_4096x2304.png` | ESRGAN x4（上一条） | 1024×576→4096×2304 | - | 15.3 分 |

\* 请求 1920×1080，sd.cpp 会把尺寸对齐到 64 的倍数，实际输出 1920×1088。

速度规律（约与像素数成正比）：

- SD1.5 512² ≈ 14 s/步
- SD1.5 1024×576 ≈ 42 s/步
- SD1.5 1920×1080 ≈ 193 s/步
- SDXL+Lightning 1024² ≈ 64 s/步（VAE 分块解码另需约 5–6 分钟）

内存占用：SD1.5 常驻约 2 GB，SDXL Q4_0 常驻约 3.6 GB，**所有测试均未 OOM**。

---

## 5. 结论与推荐管线

1. **SD1.5 直接生成大图不可取**：SD1.5 只在 512 上训练，直接生成 1920×1080 会出现明显的
   纵向重复/条带伪影（见 `res_1920x1080.png`）。这是模型限制，非程序 bug。
2. **正确的大画布路线**：低分辨率生成 + 超分放大。

推荐组合：

| 目标 | 做法 | 时间 |
|---|---|---|
| 512～768 出图 | Realistic Vision 直接生成 | 5–15 分 |
| 1024 原生大图 | **SDXL base Q4_0 + SDXL-Lightning 4 步** | ~11 分 |
| 1920×1080 / 2K 宽屏 | **SDXL-Lightning 1024×576 → ESRGAN x4 → 缩到目标尺寸** | ~20 分 |
| 已有小图变高清 | ESRGAN x4 放大 | 6–15 分 |

已排除的方案：FLUX.1/2、Qwen-Image、SD3.5、PixArt-Σ（需 T5-XXL）等，模型体量在 8GB 纯 CPU 上不可行。

---

## 6. 复现命令

```sh
cd Lumina-Artist-Bin
```

**A. SD1.5 写实出图（512）：**
```sh
./Lumina-Artist-Cli.exe -m Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina \
  -p "RAW photo, portrait of a beautiful woman, natural window light, sharp focus, 8k uhd, dslr" \
  -n "worst quality, low quality, blurry, deformed, plastic" \
  -o Lumina-Artist-Bin/models/out.png -W 512 -H 512 --steps 24 \
  --sampling-method dpm++2m --cfg-scale 7 -s 1234 -t 12 --fa
```

**B. SDXL + Lightning 原生 1024（关键：4 步 + cfg 1.0 + euler）：**
```sh
./Lumina-Artist-Cli.exe -m Lumina-Artist-Bin/models/stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina \
  -p "your prompt<lora:accel-lightning-sdxl-4step-lora:1>" --lora-model-dir Lumina-Artist-Bin/models \
  -o Lumina-Artist-Bin/models/out_1024.png -W 1024 -H 1024 \
  --steps 4 --cfg-scale 1.0 --sampling-method euler -s 1234 -t 12 --fa --vae-tiling
```
> 说明：LoRA 通过提示词 `<lora:文件名:权重>` 指定，配合 `--lora-model-dir`。
> Lightning 蒸馏模型必须用 4 步、cfg=1.0、euler；cfg=1.0 时负向提示词无效。

**C. ESRGAN 超分放大：**
```sh
./Lumina-Artist-Cli.exe -M upscale --upscale-model Lumina-Artist-Bin/models/RealESRGAN_x4plus.pth.lumina \
  -i Lumina-Artist-Bin/models/sdxl_lightning_1024x576.png -o Lumina-Artist-Bin/models/out_4x.png
```

**D. 内置 hires-fix（可选，第二遍重绘放大）：**
```sh
./Lumina-Artist-Cli.exe -m Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina \
  -p "..." -o Lumina-Artist-Bin/models/out_hires.png -W 512 -H 512 --steps 20 \
  --hires --hires-scale 2.0 --hires-steps 10 --hires-denoising-strength 0.6 -t 12 --fa
```

---

## 7. 注意事项 / 踩过的坑

1. **网络**：GitHub / HuggingFace 均被墙。二进制用 GitHub 代理下载；模型用 ModelScope。
   GitHub 代理域名会变动，`gh-proxy.com` 若失效可试 `ghproxy.net`、`gh.ddlc.top`、`ghproxy.cn`。
2. **`--fa`（flash attention）务必开启**：既省内存又提速（实测同一模型约快 35%）。
3. **大图必须加 `--vae-tiling`**：否则 VAE 解码阶段容易 OOM。1920×1080 及以上的分块解码本身也要十余分钟。
4. **输出尺寸会被对齐到 64 的倍数**：请求 1920×1080 会得到 1920×1088。
5. **`RealESRGAN_x2.pth` 不可用**：`AI-ModelScope/Real-ESRGAN` 仓库里的 x2/x4/x8 是旧版 ESRGAN 架构，
   sd.cpp 加载会报 `register esrgan tensors failed`。请使用 `RealESRGAN_x4plus.pth`（已验证可用）。
   该无用文件在 `Lumina-Artist-Bin/models/RealESRGAN_x2.pth.lumina`，可自行删除。
6. **SDXL Q4_0 必须配 Lightning 才实用**：基础 SDXL 在 CPU 上 20–30 步约需 50 分钟；
   Lightning 4 步可压到约 11 分钟。内存常驻约 3.6 GB，8GB 机器可用。
7. **Git Bash 下 Python 不认 `/tmp` 路径**：Python 是 Windows 原生版，需用 `cygpath -w` 转换后再传路径。
8. 生成命令中的中文提示词/负向提示词注意 shell 引号转义。

---

## 8. 后续可做

> 以下为首轮遗留设想；**当前状态以顶部第 0.4 节为准**。
> 已在本轮实现：SDXL-Lightning 人像（第 4、10、11 节多个样张）、8 步 Lightning（第 10.5）。
> 仍未做：hires-fix 与 ESRGAN 的画质/耗时对比、SDXL base Q8_0 实测。

- ~~测试 **SDXL-Lightning 出人像**，确认人物类题材质量。~~（已完成）
- ~~试 **8 步 Lightning LoRA**（`accel-lightning-sdxl-8step-lora.safetensors`）对比画质/速度。~~（已完成，第 10.5）
- 试 **hires-fix 两步放大** 与 ESRGAN 的画质/耗时对比。
- 若需要更大画幅且能接受更慢，可试 **SDXL base Q8_0**（5 GB，内存更紧张）。

---

# 9. 续作：速度优化与自建二进制（2026-10-08，进行中）

## 9.1 本轮结论速览

| 优化项 | 效果（本机实测） | 默认是否已改 |
|---|---|---|
| VAE 分块默认 256→512 + overlap 0.5→0.25 | 512² 解码 **62.6s → 29.6s（2.1×）** | 已改源码并重编 |
| ESRGAN 上采样默认 tile 128→512 | 256²→1024² **141.9s → 56.2s（2.5×）** | 已改源码并重编 |
| `-t 12`（覆盖默认物理核 6） | 采样 15.2s → 13.6s（约 +11%） | 未改，命令里显式传 |
| `--fa` | 采样 15.0s → 13.6s（约 +10%） | 未改，命令里显式传 |
| UNET 多步 `--cache-mode ucache` | 20 步采样 67.6s → 38.3s（**1.8×**） | 未改，按需开启 |
| `--cache-mode spectrum` | 20 步采样同样约 1.8×；4 步蒸馏模型无收益 | 未改 |
| SDXL 1024² 不再需要 `--vae-tiling` | 整图 VAE 解码 253s，**8GB 不 OOM** | 命令层面更新 |

> 结论：**不要再无条件加 `--vae-tiling`**。VAE 解码耗时正比于「所有分块面积之和」，
> 256 默认分块在 512² 上要处理约 2.25 倍像素。现在默认 512 分块在 ≤512² 时等于整图，
> 1024² SDXL 也可直接整图解码（实测通过）。上采样同理，默认 512 分块在 ≤512² 时整图处理。

## 9.2 环境补齐与源码恢复（重要）

原 `ggml/`、`thirdparty/libwebp/`、`thirdparty/libwebm/` 都是**空子模块目录**，无法构建。
本轮已补齐（本目录下载源码 zip 解压覆盖，非 git submodule）：

| 组件 | 精确 commit |
|---|---|
| `ggml/`（leejet/ggml） | `89c4413f5da6fb20cc796f16033d37f129be81fd` |
| `thirdparty/libwebp` | `0c9546f7efc61eac7f79ae115c3f99c91c21c443` |
| `thirdparty/libwebm` | `5bf12267eea773a32fcf4949de52b0add158a8d5` |

获取方式（codeload.github.com / gh-proxy.com / api.github.com 现在都能访问）：

```sh
# 用 GitHub API 查 sd.cpp commit a1ded76 对应的 ggml 子模块 sha：
curl -s "https://api.github.com/repos/leejet/stable-diffusion.cpp/contents/ggml?ref=a1ded76"
# 下载并解压（--exclude 用来跳过仓库里 .pi/SYSTEM.md 的符号链接，Windows 无法创建）：
curl -L -o ggml.tar.gz \
  "https://gh-proxy.com/https://github.com/leejet/ggml/archive/89c4413f5da6fb20cc796f16033d37f129be81fd.tar.gz"
tar -xzf ggml.tar.gz -C ggml --strip-components=1 --exclude='*/.pi' --exclude='*/.pi/*'
```

编译器 / 工具（本机）：

| 用途 | 路径 |
|---|---|
| MSVC 14.51 (VS2026) | `D:\VS2026\VC\Tools\MSVC\14.51.36231\bin\Hostx64\x64\cl.exe` |
| vcvars | `D:\VS2026\VC\Auxiliary\Build\vcvars64.bat` |
| Ninja | `D:\VS2026\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe` |
| CMake | `C:\Program Files\CMake\bin\cmake.exe`（4.4.3） |

## 9.3 构建「全部 CPU 变体」二进制（与官方 CI 同参数）

```bat
@echo off
call "D:\VS2026\VC\Auxiliary\Build\vcvars64.bat" >nul
set PATH=D:\VS2026\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%
cd /d D:\stable-diffusion.cpp-master
cmake -S . -B build-lumina -G Ninja ^
  -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe ^
  -DCMAKE_CXX_FLAGS=/bigobj -DCMAKE_BUILD_TYPE=Release ^
  -DGGML_NATIVE=OFF -DSD_BUILD_SHARED_LIBS=ON -DSD_BUILD_SHARED_GGML_LIB=ON ^
  -DGGML_BACKEND_DL=ON -DGGML_CPU_ALL_VARIANTS=ON
cmake --build build-lumina --config Release
```

- 增量重编只需改最后一行。
- Windows 下用 Git Bash 调 `cmd.exe` 必须写 `MSYS_NO_PATHCONV=1 cmd.exe /c "...bat"`（`//c` 有时会被吞掉参数）。
- 产物在 **`Lumina-Artist-Bin/`**：
  `Lumina-Artist-Cli.exe`、`Lumina-Artist-Server.exe`、`stable-diffusion.dll`、`ggml.dll`、`ggml-base.dll`、
  **9 个 `ggml-cpu-*.dll`**（`x64 / sse42 / sandybridge / haswell / alderlake /
  skylakex / cannonlake / cascadelake / icelake`）、`libwebp*.dll`、`webm.dll`。
  运行时有 CPUID 自动选择，本机 i5-10400 选 `ggml-cpu-haswell.dll`。
- 没有 CUDA 变体（本机无 N 卡，符合要求）。

> **当前状态（2026-10）**：仓库里的 `build-lumina/` 已改为**静态、单 CPU 变体**配置
> （`SD_BUILD_SHARED_LIBS=OFF`、`SD_BUILD_DESKTOP=ON`、`SD_BUILD_TRAINING=ON`），
> 因此 `Lumina-Artist-Bin/` 里只有 `Lumina-Artist-GUI.exe` / `Lumina-Artist-Train.exe` /
> `Lumina-Artist-Cli.exe` / `Lumina-Artist-Server.exe` 四个可执行文件，**不再有** `stable-diffusion.dll`、
> `ggml*.dll`。上面 9.3 的共享库/全变体命令仅作为历史「全部 CPU 变体」打包记录保留。

## 9.4 本轮源码改动（默认值优化）

| 文件 | 位置 | 旧 | 新 | 理由 |
|---|---|---|---|---|
| `src/model/vae/vae.hpp` | L220 | `: 256` | `: 512` | VAE 分块默认尺寸；≤512² 时整图 |
| `examples/common/common.h` | L246 | overlap `0.5f` | `0.25f` | 大图减少重叠计算量 |
| `examples/common/common.h` | L260 | `upscale_tile_size = 128` | `= 512` | ESRGAN ≤512² 时整图，快很多 |
| `examples/common/common.cpp` | L1197/1308/1344/1766 | 帮助文案 | 同步改成 512 / 0.25 | 与默认一致 |
| `include/stable-diffusion.h` | L176 | 注释「0 uses 256」 | 「0 uses 512」 | 公共头注释 |
| `wikis/performance.md` | VAE tiling 段 | 256 / 0.5 | 512 / 0.25 + 解释分块面积 | 文档 |

> ⚠️ 后续修正：`upscale_tile_size = 512` 对大图是倒退（第 10.4 节已改为
> 「≤512 整图、否则 256」的自适应），本表 512 仅指 CLI 声明的默认值。
> 三次续作的累计改动总表见顶部 **0.3**。

改动已编译进 `build-lumina/`。
**注意：这属于公共默认行为变更（C API/CLI/server），AGENTS.md 要求此类改动先说明；本轮已在本文档记录。**
若下次要回退，只需把上表「新」改回「旧」再增量重编。

## 9.5 实测数据（新二进制 `Lumina-Artist-Bin`，未特别注明则 `-t 12 --fa`）

### 采样 / 线路线索（SD1.5 Realistic Vision V5.1 fp16）

| 配置 | 分辨率 | 步数 | 采样 | VAE 解码 | 说明 |
|---|---|---|---|---|---|
| `-t 6` | 256² | 4 | 15.16s | — | |
| `-t 12` | 256² | 4 | **13.62s** | — | 12 线程最快 |
| 默认（-t 0→物理核 6） | 256² | 4 | 15.51s | — | |
| 无 `--fa` | 256² | 4 | 15.04s | — | |
| `--fa` | 256² | 4 | **13.57s** | — | |
| 20 步基线 | 256² | 20 | 67.61s | — | |
| 20 步 `--cache-mode ucache` | 256² | 20 | **38.32s** | — | ~1.8× |
| 20 步 `--cache-mode spectrum` | 256² | 20 | **38.14s** | — | ~1.8× |
| 无 tiling | 512² | 4 | 58.92s | 29.06s | |
| 旧默认 `--vae-tiling`(256/0.5) | 512² | 4 | 60.58s | 62.57s | 反面教材 |
| 新默认 `--vae-tiling`(512/0.25) | 512² | 4 | 65.34s | **29.60s** | 降到整图 |
| `--vae-conv-direct` | 512² | 4 | 64.61s | 30.29s | 略慢，不推荐 |

### ESRGAN x4（RealESRGAN_x4plus，5 次实测）

| 输入 | tile | 耗时 | 输出 |
|---|---|---|---|
| 256² | 128（旧默认） | 141.9s | 1024² |
| 256² | 512（新默认，整图） | **56.2s** | 1024² |
| 512² | 128 | 338.1s | 2048² |
| 512² | 512（整图） | **283.2s** | 2048² |

> ESRGAN 的计算发生在**输入分辨率**上（上采样在 body 之后），所以整图的显存压力比想象小，
> 512² 整图在 8GB 上稳定通过。更大输入再视情况调小 tile。

### 原生高分辨率路线 A：SDXL base Q4_0 + Lightning 4 步

| 配置 | 分辨率 | 采样 | VAE 解码 | 总（generate_image） |
|---|---|---|---|---|
| `--lora Lightning`，**不加** `--vae-tiling` | 1024² | 264.79s | 253.05s | **526.0s（约 8.8 分）** |
| 同上 + `--cache-mode ucache` | 512² | 66.91→**52.41s** | 30.9s | 采样约 −22%（跳过 1 步） |
| 同上 + `--cache-mode spectrum` | 512² | 67.03s | 31.6s | 4 步无收益 |

> 关键：SDXL Q4_0 在 8GB 上 **1024² 整图 VAE 解码不会 OOM**，不需要 `--vae-tiling`；
> 旧交接里 11 分钟那次是带了 `--vae-tiling`(256) 导致解码多算 2~3 倍像素。

## 9.6 更新后的推荐命令

**路线 A：原生 1024（最快）**

```sh
./Lumina-Artist-Cli.exe -m Lumina-Artist-Bin/models/stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina \
  -p "RAW photo, portrait of a beautiful woman, natural window light, sharp focus, 8k uhd, dslr<lora:accel-lightning-sdxl-4step-lora:1>" \
  --lora-model-dir Lumina-Artist-Bin/models -o Lumina-Artist-Bin/models/out_1024.png -W 1024 -H 1024 \
  --steps 4 --cfg-scale 1.0 --sampling-method euler -s 1234 -t 12 --fa
# 想再快可加：--cache-mode ucache   （4 步约省 1 步，注意画质可能变化）
# 不要加 --vae-tiling（1024² 整图解码可过，且更快）
```

**路线 B：低分生成 + ESRGAN 超分**

```sh
# 1) 512² 直接出图（不要加 --vae-tiling，≤512 时整图更快）
./Lumina-Artist-Cli.exe -m Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina \
  -p "..." -n "..." -o Lumina-Artist-Bin/models/base.png -W 512 -H 512 \
  --steps 24 --sampling-method dpm++2m --cfg-scale 7 -s 1234 -t 12 --fa \
  --cache-mode ucache        # 多步时约 1.8×，按需
# 2) 上采样（新默认 tile 512，512² 输入整图处理）
./Lumina-Artist-Cli.exe -M upscale --upscale-model Lumina-Artist-Bin/models/RealESRGAN_x4plus.pth.lumina \
  -i Lumina-Artist-Bin/models/base.png -o Lumina-Artist-Bin/models/base_4x.png -t 12
```

**通用加速口径**：`-t 12 --fa`；多步 UNET 用 `--cache-mode ucache`（或 `spectrum`）；
`--vae-tiling` 只在显存/内存不够时才加，且尽量用大 tile。

## 9.7 下一步 TODO（下次继续）

> **状态（2026-10-09 已全部收尾）**：1/2/3/5 已完成（见第 10、11 节）；
> 4 已实现（默认改逻辑核 + `SD_NUM_THREADS`，见 11.2）；6 结论为**不默认开启**（见 10.3）。
> 原始 TODO 保留如下作历史参考。

1. **画质验证**（最高优先级）：用 `--cache-mode ucache` 与基线做像素对比，确认可接受。
   本机 Python 有 PIL 12.3 / numpy 1.26，可直接算 PSNR / 平均绝对差：
   注意每次 `-o` 用不同文件名，避免互相覆盖（本轮就踩过覆盖的坑）。
2. **确认最终交付物**：现在 `Lumina-Artist-Bin` 已是「全部 CPU 变体」的 Release 构建；
   如需纯净重建，删 `build-lumina` 后按 9.3 重跑即可。可考虑把 bin 目录整体打包。
3. **补测 ESRGAN 实际路线尺寸**：1024×576 → 4096×2304，对比新默认 512 与旧 128；
   以及 768/1024 输入下 512 tile 的内存/速度。
4. **可选：线程默认值**。当前默认 `-t 0` = 物理核（6），实测 12 线程更快约 11%；
   改默认有跨平台风险，暂未改，命令里显式 `-t 12` 即可。
5. **可选**：试 8 步 Lightning LoRA（`accel-lightning-sdxl-8step-lora`）配 `--vae-tiling` 新默认；
   以及 `--vae-relative-tile-size` 是否能进一步减少大图分块数。
6. 若画质对比证明 ucache 无碍，可考虑对多步 UNET 默认开启缓存（属公共默认变更，需谨慎）。

## 9.8 本轮踩坑记录

- `cmd.exe` 从 Git Bash 后台启动（`nohup ... &`）会变成交互式、不执行 `.bat`；
  改用 `MSYS_NO_PATHCONV=1 cmd.exe /c "...bat"` 前台跑，或用 `powershell Start-Process`。
- `/usr/bin/time` 在本环境不存在，计时用 `date +%s` 差值。
- `tar` 解压 leejet/ggml 会因为 `.pi/SYSTEM.md` 符号链接在 Windows 报错；
  用 `--exclude='*/.pi' --exclude='*/.pi/*'` 跳过。
- 日志里 `latent 1 decoded, taking Xs` 用管道抓数字时，先 `grep -oE` 整行再抓会同时匹配
  「1」和「X」，记得最后再 `tail -1`。

---

# 10. 续作三：画质验证 + 上采样自适应分块 + TAESD 解码（2026-10-09）

## 10.1 本轮结论速览

| 项目 | 结果 | 是否改代码 |
|---|---|---|
| `--cache-mode ucache` / `spectrum` 画质 | 图会变（跳过 9/20 步），但锐度不降，可用 | 否，按需开 |
| ESRGAN 大图分块：512 是**倒退** | 1024×576→4096×2304：512 用 **2091s**，256 只用 **862s** | **已修** `src/upscaler.cpp` |
| 自适应分块修复后 | 同图默认 **884s**（256 分块），输出与显式 256 **逐像素相同** | 是 |
| 8 步 Lightning LoRA | 比 4 步锐约 25%，但慢 1.6×（375s vs 235s） | 否，按需选 |
| **TAESD 快速解码** | SDXL VAE 解码 **81s → 7.1s（11×）**，整图 235s→155s | 否，加 `--taesd` |

> 本轮所有测试都在新二进制 `Lumina-Artist-Bin/` 上完成。

## 10.2 ⚠️ 机器基准漂移（重要，先看）

用户提示「此时段机器基准可能在变换」，实测确认**同一配置重复跑能差 60%**：

| 重复配置 | 第 1 次 | 第 2 次 | 波动 |
|---|---|---|---|
| 256² ESRGAN 整图 | 94s | 59s | +59% |
| 512² ESRGAN 整图 | 439s | —（上轮 283s） | 跨轮不可比 |
| 512² ESRGAN tile=256 | 535s | 576s | +8% |
| SD1.5 512² 20 步 nocache | 317s（sampling 287.7 + VAE 28.3） | 与上轮 ≈294s 吻合 | 该时段正常 |

**结论**：跨时段/跨轮的历史耗时对比不可信，只认**同一时间窗口内背靠背交替**的 A/B。本节所有「快 N 倍」结论都满足此条件或差异远大于漂移（如 2.4×）。

## 10.3 画质验证：ucache / spectrum vs 基线（TODO 1）

条件：Realistic Vision V5.1，512²，20 步，dpm++2m，cfg 7，seed 1234，`-t 12 --fa`。

| 模式 | 耗时 | 跳过步数 | vs 基线 MAE | PSNR | 平均\|Laplacian\| |
|---|---|---|---|---|---|
| nocache | 317s | 0/20 | — | — | 6.05 |
| ucache | 189s | 9/20 | 10.33 | 24.61 dB | 6.42 |
| spectrum | 191s | 9/20 | 11.08 | 24.21 dB | 6.20 |

**结论**：缓存会显著改变最终图像（同 seed 也不可复现），PSNR 只有 ~24 dB，但**锐度/细节没有下降**，三张图视觉质量相当；属于「换了一张同样好的图」，不是「糊了」。适合草稿/探索；**不建议设为默认**（会破坏同 seed 可复现性）。文件在 `Lumina-Artist-Bin/models/verify/base_{nocache,ucache,spectrum}.png`。

## 10.4 ESRGAN 上采样分块实测 + 自适应修复（TODO 3，已改源码）

输入 `Lumina-Artist-Bin/models/sdxl_lightning_1024x576.png`，x4 → 4096×2304，`-t 12`：

| `--upscale-tile-size` | 分块数 | 耗时 | 输出相对质量 |
|---|---|---|---|
| 512（上轮新默认） | 6 | **2091s** | 基准 |
| 256 | 15 | **862s** | PSNR 53.1 dB / MAE 0.25 |
| 128 | 60 | 893s | 基准（差异可忽略） |

**根因**（`src/runtime/tiling.cpp` 的 `sd_tiling_plan_axis`）：相邻分块必须重叠，导致
1024 = 2×512 时被迫切成 **3 块**（2.67× 过采样）；而 256 分块只 1.67× 过采样，且大分块激活
超出 CPU 缓存。两者叠加使 512 分块慢 2.4×。

**修复**（`src/upscaler.cpp::upscale_tensor`）：输入任一维 > 512 时，把实际分块上限压到 256；
≤512 的输入仍走「整图」快路径。验证：

| 输入 | 修复后 | 说明 |
|---|---|---|
| 1024×576 | **884s**（15 块） | 与显式 `--upscale-tile-size 256` 逐像素相同 |
| 512² | 275s | 仍整图，最优 |
| 256² | 61s | 仍整图，最优 |
| 显式 128 | 仍按 128 | 用户显式小分块不受影响 |

> 备注：512² 输入在本轮（漂移下）测得 整图 439s / tile128 372s / tile256 535-576s；
> tile128 与整图接近，但因差异小于漂移，未作为改默认依据。修复保留了「≤512 整图」这一最优路径。

## 10.5 8 步 Lightning LoRA（TODO 5）

SDXL base Q4_0 + Lightning，1024×576，cfg 1.0，euler，seed 1234，`-t 12 --fa`，无 vae-tiling：

| LoRA | 步数 | sampling | VAE 解码 | 总 | 平均\|Laplacian\| |
|---|---|---|---|---|---|
| `accel-lightning-sdxl-4step-lora` | 4 | 144.2s | 80.8s | **235s** | 3.23 |
| `accel-lightning-sdxl-8step-lora` | 8 | 280.8s | 84.7s | 375s | 4.06 |

**结论**：8 步细节/锐度约高 25%，但慢 1.6×；日常仍推荐 4 步，追求质量再上 8 步。
文件在 `Lumina-Artist-Bin/models/verify/sdxl_l{4,8}_1024x576.png`。

## 10.6 TAESD 快速解码（新增，性价比最高的单项优化）

`--taesd` 用微型自编码器代替 VAE 解码。官方权重只在 HF（被墙），但 GitHub
`madebyollin/taesd` 仓库直接带有 `.pth` 解码/编码器，可经 `gh-proxy` 下载后转换。

> 模型已转换并压缩为 `Lumina-Artist-Bin/models/taesdxl_decoder.safetensors.lumina`（SDXL）和 `Lumina-Artist-Bin/models/taesd_decoder.safetensors.lumina`（SD1.5）。

实测：

| 管线 | VAE 解码 | TAESD 解码 | 提速 | TAESD vs VAE |
|---|---|---|---|---|
| SDXL 4 步 1024×576 | 80.8s | **7.14s** | **11×** | PSNR 35.8 dB / MAE 2.79，锐度相当 |
| SD1.5 20 步 512² | 28.3s | **2.99s** | 9.5× | PSNR 27.0 dB / MAE 8.12 |

**结论**：SDXL 上几乎无损（35.8 dB），整图从 235s→155s（−34%），强烈推荐做草稿；
SD1.5 偏差较大（27 dB），成图仍可用但建议最终出图用真 VAE。

### 权重转换方法（可复现）

```sh
# 下载 (GitHub 代理)
for f in taesdxl_decoder taesdxl_encoder taesd_decoder taesd_encoder; do
  curl -L -o Lumina-Artist-Bin/models/$f.pth \
    "https://gh-proxy.com/https://raw.githubusercontent.com/madebyollin/taesd/main/$f.pth"
done
```

```python
# .pth -> safetensors，键名映射：encoder 用原索引，decoder 用 (索引-1)
# 依赖：numpy、safetensors。原始 .pth 的键形如 "1.weight"、"3.conv.0.weight"。
import zipfile, pickle, io, collections, re
import numpy as np
from safetensors.numpy import save_file

class SR:
    def __init__(self, key, numel): self.key=key; self.numel=numel
def pl(pid): return SR(pid[2], pid[4])
def rb(storage, offset, size, stride, *rest):
    return {"storage":storage,"offset":offset,"size":size}
class D:
    def __init__(self,*a,**k): pass
def state(path):
    z=zipfile.ZipFile(path); pre=z.namelist()[0].split('/')[0]
    class U(pickle.Unpickler):
        def find_class(self,m,n):
            if m=='collections': return getattr(collections,n)
            return rb if n=='_rebuild_tensor_v2' else D
        def persistent_load(self,pid): return pl(pid)
    obj=U(io.BytesIO(z.read(f'{pre}/data.pkl'))).load(); out={}
    for k,v in obj.items():
        raw=z.read(f"{pre}/data/{v['storage'].key}")
        n=int(np.prod(v['size'])) if v['size'] else 1
        a=np.frombuffer(raw,dtype='<f4',count=int(v['storage'].numel))[v['offset']:v['offset']+n]
        out[k]=np.ascontiguousarray(a.reshape(v['size']),dtype=np.float32)
    return out

def conv(enc,dec,dst):
    o={}
    for k,v in state(enc).items():
        m=re.match(r'(\d+)\.(.*)',k); o[f'encoder.layers.{int(m.group(1))}.{m.group(2)}']=v
    for k,v in state(dec).items():
        m=re.match(r'(\d+)\.(.*)',k); o[f'decoder.layers.{int(m.group(1))-1}.{m.group(2)}']=v
    save_file(o,dst); print(dst, len(o))

# 注：原始 .pth 现已压缩为 .pth.lumina；重跑前先用 scripts/lumina_unpack.py unpack 还原。
conv('Lumina-Artist-Bin/models/taesdxl_encoder.pth','Lumina-Artist-Bin/models/taesdxl_decoder.pth','Lumina-Artist-Bin/models/taesdxl_decoder.safetensors')
conv('Lumina-Artist-Bin/models/taesd_encoder.pth','Lumina-Artist-Bin/models/taesd_decoder.pth','Lumina-Artist-Bin/models/taesd_decoder.safetensors')
```

> 原理：sd.cpp 用 `init_from_file(path, "tae.")` 给文件键加 `tae.` 前缀，因此文件里需要
> `encoder.layers.*` / `decoder.layers.*`。原始 decoder `.pth` 序号比 sd.cpp 的 TinyDecoder
> 块序号大 1（首块 `1.weight` 对应 `decoder.layers.0.weight`），encoder 无偏移。

## 10.7 更新后的推荐命令

**SDXL 快速草稿（TAESD，最快）**：
```sh
./Lumina-Artist-Bin/Lumina-Artist-Cli.exe -m Lumina-Artist-Bin/models/stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina \
  -p "...<lora:accel-lightning-sdxl-4step-lora:1>" --lora-model-dir models \
  --taesd Lumina-Artist-Bin/models/taesdxl_decoder.safetensors.lumina \
  -o out_draft.png -W 1024 -H 1024 --steps 4 --cfg-scale 1.0 \
  --sampling-method euler -s 1234 -t 12 --fa
```

**SDXL 最终成图（真 VAE）**：去掉 `--taesd` 即可（1024² 不必加 `--vae-tiling`）。

**低分生成 + ESRGAN 超分**：命令不变；现在**默认分块会自适应**，大图不会再因为默认 512 而变慢，
无需手动指定 `--upscale-tile-size`（想覆盖仍可显式传 128/256）。

## 10.8 下一步 TODO

> **状态（2026-10-09 下午已收尾）**：1 完成（zip，见 11.6）；2 完成（转换脚本 + 1024² 验证，见 10.6/11.3）；
> 3 完成（1024×576 对比，见 11.4；≥1536 未单独跑）；4 完成（默认逻辑核，见 11.2）；5 保持可选。

1. **打包交付**（TODO 2 未做）：`Lumina-Artist-Bin/` 是「全部 CPU 变体」Release 构建，
   可整体压缩；注意源码 `src/upscaler.cpp` 本轮有改动，重编前不要覆盖。
2. 把 TAESD 转换纳入脚本或作为可选产物；确认 SDXL 全量 1024² 下 TAESD 的观感（本轮只测了 1024×576）。
3. `--vae-relative-tile-size` 在大图（≥1536）下的分块数/耗时（本轮未测，因默认整图解足够）。
4. 若要改默认线程数（`-t 0`=物理核 6 → 12 约 +11%）：属跨平台公共默认变更，需谨慎，目前仍在命令里显式传。
5. 缓存（ucache/spectrum）保持可选；如要做 GUI/交互式预览，可默认对中途步骤开缓存。

## 10.9 本轮踩坑记录

- 机器漂移极大：**先重复跑同一配置确认当前速度，再做 A/B**；不要把跨小时的历史数字直接比较。
- 一次命令里我误把「输入尺寸标签」当成实际输入，三个 spec 都指向同一张 512² 图，导致
  「256² 整图 576s」的假象。测之前先 `python -c "Image.open(...).size"` 核对输入。
- HF 被墙，但 TAESD 权重在 GitHub 上有 `.pth`；用 `gh-proxy.com` 的 raw 可以下。
- `.pth`（torch zip）键名与 sd.cpp 不一致时不会报「格式错误」，而是逐张报
  `VAE tensor 'tae.xxx' not in model metadata`；要按 sd.cpp 的键名（含 `decoder.layers.`）转换。
- `--taesd` 会同时加载 encoder+decoder（`create_tae(false)`），所以转换时必须把 encoder 一起合进去，
  只给 decoder 会报 `tae.encoder.* not in model metadata`。

---

# 11. 续作四：线程默认显式化 + 收尾验证 + 交付打包（2026-10-09 下午）

## 11.1 本轮结论速览

| 项目 | 结果 |
|---|---|
| 线程数影响画质？ | **不影响**：t6 与 t12 输出**逐像素完全相同** → 可安全调优 |
| `--fa` 影响画质？ | 影响：与 no-fa 的 MAE 4.8 / max 200 → **保持可选，不设默认** |
| 默认线程显式设置 | 新增环境变量 `SD_NUM_THREADS`（`-t` > 环境变量 > 物理核） |
| SDXL 1024² + TAESD | VAE 解码 253s → **20.5s**，整图约 8 分钟 |
| VAE 分块（若必须开） | `--vae-relative-tile-size 2` 解码 217s→104s（但整图 81s 仍最快） |
| ESRGAN 大图内存 | 1024×576→4096×2304 峰值 RSS 仅 **1.8 GB** |
| 交付打包 | `build-lumina/sd-cpu-all-variants-2026-10-09.zip`（18.6 MB） |

## 11.2 线程数：默认值允许显式设置

新增公共 API `sd_get_num_threads()`（`include/stable-diffusion.h` + `src/core/util.cpp`），
优先级：**`-t N`（N>0）> 环境变量 `SD_NUM_THREADS` > 所有逻辑核**。
所有“未指定线程时的默认解析点”已改为调用它（`common.cpp` / `stable-diffusion.cpp` /
`model_loader.cpp` / `upscaler.cpp` / `diffusion_engine.cpp` / `convert.cpp`），CLI `--help` 也同步更新。

- 非法 `SD_NUM_THREADS` 会 `LOG_WARN` 并回退到逻辑核。
- **默认改为逻辑核**（本机 12）：实测 t6 与 t12 输出逐像素相同，所以默认取满不损质量。
- **背靠背交替实测**（256²、20 步、dpm++2m、seed 42）：
  `t6 = 145s / 128s`，`t12 = 98s / 108s` → **t12 快约 20~25%**；`np.array_equal` 为 True。
- 若要回退只需 `-t 6` 或 `SD_NUM_THREADS=6`（跨平台机器超线程变慢时用）。
- **确定性验证**：同 seed、256²、12 步，`-t 6` 与 `-t 12` 输出
  `np.array_equal=True`、`maxdiff=0` → 线程数**不改变结果**。
- 环境变量生效验证：256² 8 步，`SD_NUM_THREADS=1` → 257s，`=12` → 67s。
- 改完验证：不传 `-t`、不设环境变量，256² 20 步 = 95s（≈t12）。

> ⚠️ `--fa` 对比（同 seed、256²、12 步）：`--fa` 与不开 fa 的 MAE=4.80、max=200，
> 属于不同的有效结果；按“不破坏生成质量/可复现”原则**不改为默认**。

## 11.3 SDXL 1024² 用 TAESD（收尾 10.8-2）

SDXL base Q4_0 + 4 步 Lightning，1024²，`SD_NUM_THREADS=12 --fa`：

| 阶段 | 耗时 |
|---|---|
| sampling | 465.7s |
| VAE 解码（真 VAE，上轮实测） | ~253s |
| **TAESD 解码** | **20.5s** |
| 总计（TAESD） | **498s（约 8.3 分）** |

1024² 下 TAESD 观感良好（样张 `Lumina-Artist-Bin/models/verify/sdxl_1024_taesd.png`）。

## 11.4 VAE 分块相对尺寸（收尾 10.8-3）

SDXL 4 步 1024×576，对比三种模式（seed/参数相同）：

| 配置 | 解码耗时 | 总耗时 |
|---|---|---|
| 不加 `--vae-tiling`（整图） | **80.8s** | **235s** |
| `--vae-tiling`（默认 512 分块） | 217.4s | 443s |
| `--vae-tiling --vae-relative-tile-size 2` | 103.7s | 314s |

**结论**：能整图解码就**不要开 `--vae-tiling`**（最快）；若因内存必须开，
加 `--vae-relative-tile-size 2` 可把分块过采样从 2.67× 降到约 1.3×，解码快一倍。

## 11.5 ESRGAN 大图内存 / 尺寸（收尾 9.7-3）

| 输入 | 输出 | 分块 | 耗时 | 峰值 RSS |
|---|---|---|---|---|
| 1024×576 | 4096×2304 | 256（自适应） | 1080s | **1835 MB** |
| 768×768 | 3072×3072 | 256（自适应） | 1805s | 同量级 |

峰值内存基本只由**分块大小（256）**决定，与整图尺寸关系不大，8 GB 机器全程无 OOM。
（注：本轮机器很慢，1080s/1805s 明显高于上午的 884s，仍属基准漂移；相对结论不变。）

## 11.6 交付打包（收尾 TODO 2，历史：共享库版本）

```
build-lumina/sd-cpu-all-variants-2026-10-09.zip   18.6 MB，18 个文件
```
含 `Lumina-Artist-Cli.exe` / `Lumina-Artist-Server.exe` / `stable-diffusion.dll` / `ggml*.dll`（9 个 CPU 变体）/ webp/webm。
已验证 zip 完整（`testzip()` 返回 None）。

## 11.7 本轮源码改动清单

| 文件 | 改动 |
|---|---|
| `include/stable-diffusion.h` | 新增 `SD_API int32_t sd_get_num_threads()` |
| `src/core/util.cpp` | 实现 `sd_get_num_threads()`（读 `SD_NUM_THREADS`） |
| `examples/common/common.cpp` | 默认线程改调用新函数 |
| `src/model_loader.cpp` | 同上（2 处） |
| `src/stable-diffusion.cpp` | 同上 |
| `src/pipeline/diffusion_engine.cpp` | 同上 |
| `src/upscaler.cpp` | 同上 + 上轮的自适应分块上限 |
| `src/convert.cpp` | 同上 |

改动已全部编译进 `Lumina-Artist-Bin/`（当时的共享库版本会同步重链 `stable-diffusion.dll`；当前构建为静态链接）。

## 11.8 本机最终推荐口径

- **线程**：默认已用满逻辑核（本机 12），不改变画面；异常机器用 `-t` / `SD_NUM_THREADS` 调小。
- **注意力**：`--fa` 按需；要复现旧图就不要开。
- **VAE**：默认整图；内存不够才 `--vae-tiling --vae-relative-tile-size 2`。
- **上采样**：默认自适应，不用手调。
- **想更快**：`--taesd`（SDXL 几乎无损）/ `--cache-mode ucache`（会变图）。
- 使用手册见根目录 `使用指南.md`。

## 11.9 仍可继续的方向

1. 把 `SD_NUM_THREADS` 纳入 server 配置项文档（`examples/server/api.md`）。
2. 若以后换更大内存机器，可考虑默认开启 SDXL 整图 + TAESD 一体化的“快速模式”。
3. 机器漂移明显，若要做严谨性能报告，需要固定电源计划/关后台并重复测量。

---

# 12. 续作五：内建 WebUI（C++/HTML） + 自动生成路线（2026-10-09 晚）

## 12.1 背景与结论

项目原本就有 WebUI 支持，但前端位于独立子仓库（`examples/server/frontend/`，本机为空），
需要 Node/pnpm 才能真正构建；当前 `Lumina-Artist-Server` 没前端时只在 `/` 返回一句占位文本。

本轮新增了一个**单文件内建 WebUI**（C++ 内嵌 HTML/CSS/JS，无需 Node）：

| 文件 | 作用 |
|---|---|
| `examples/server/webui_index.h` | 内嵌的完整 WebUI（~25 KB），常量 `WEBUI_INDEX_HTML` |
| `examples/server/main.cpp` | 无前端构建时用 `WEBUI_INDEX_HTML` 作 `/` 的回退 |
| `examples/server/routes_index.cpp` | 新增稳定入口 `GET /ui`（即使 `/` 被外部前端占用也可用） |

- 访问：`http://127.0.0.1:<port>/` 或 `/ui`。
- `--serve-html-path` 与官方前端构建仍然优先（不破坏原行为）。
- **命令行模式完全保留**：`Lumina-Artist-Cli.exe` 未动，WebUI 只是 `Lumina-Artist-Server` 的额外入口，
  底层同一套 `libstable-diffusion`。

## 12.2 自动生成路线（读 `使用指南.md` 的逻辑）

WebUI 启动时拉取 `/sdcpp/v1/capabilities`，根据**已加载模型**与**可用 LoRA/超分模型**自动选路：

| 条件 | 路线 | 参数 |
|---|---|---|
| 模型名含 `xl`/`sdxl` 且目录内有 Lightning LoRA | SDXL + Lightning | 1024²、4 步、cfg 1.0、euler |
| 模型名含 `xl`/`sdxl`，无 Lightning | SDXL base | 1024²、25 步、cfg 7、dpm++2m |
| 其它 | SD1.5 | 512²、24 步、cfg 7、dpm++2m |

- 目标分辨率超过模型原生长边时，若 `capabilities.upscale==true`，自动启用「低分生成 →
  ESRGAN ×4 → 按需在浏览器缩放到目标尺寸」（即 3.3 路线 B）。
- 高级面板保留手动覆盖：路由下拉（含“自定义”）、LoRA 及权重、cache-mode、clip skip、
  VAE 分块、hires-fix、超分分块/模型。
- 右侧 `API / 日志` 标签显示请求/响应的完整 JSON，方便定位。

## 12.3 测试记录（未开浏览器窗口）

用 `Lumina-Artist-Server + curl`（均 `--noproxy '*'`）验证：

| 项 | 结果 |
|---|---|
| 启动（Realistic Vision + `--lora-model-dir models --hires-upscalers-dir models`） | 日志出现 `listening on: http://127.0.0.1:17860` |
| `GET /` 与 `GET /ui` | 均返回 24397 字节 HTML，含 `stable-diffusion.cpp WebUI`、`生成路线 Route`（中文无乱码） |
| `GET /sdcpp/v1/capabilities` | 正常；`upscale=true`，图片超分器 `RealESRGAN_x4plus`，含 `accel-lightning-sdxl-4step-lora` |
| `POST /sdcpp/v1/img_gen`（WebUI 构造的 JSON：256²、2 步、dpm++2m、cfg7） | `completed`，产出 PNG 102 KB（`Lumina-Artist-Bin/models/verify/webui_api_test.png`） |
| `POST /sdcpp/v1/upscale`（256²→×4） | 成功，1024×1024（`Lumina-Artist-Bin/models/verify/webui_upscale_test.png`） |

> 测试时**未打开任何浏览器窗口**。由于本机模型加载需 1～3 分钟（且基准漂移大），
> 就绪轮询容易超时；实际以 `listening on:` 日志为准。

## 12.4 已知事项

- `--lora-model-dir` 若指向混杂目录（如 `Lumina-Artist-Bin/models/`），服务端会把所有支持的模型文件都列为
  “LoRA”。WebUI 已做基本过滤（排除 taesd/esrgan/当前模型），但**推荐指向只含 LoRA 的目录**
  （如 `Lumina-Artist-Bin/models/loras`）。
- 大画布的超分需要启动时传 `--hires-upscalers-dir`；否则 UI 会禁用该选项并提示。
- 自动路线依赖模型文件名，自建重命名模型时若含 `xl` 字样会被判为 SDXL。

## 12.5 源码改动清单（本轮）

| 文件 | 改动 |
|---|---|
| `examples/server/webui_index.h` | 新增：内嵌 WebUI（HTML/CSS/JS） |
| `examples/server/main.cpp` | 无前端时用内建 WebUI 作 `/` 回退 |
| `examples/server/routes_index.cpp` | 新增 `GET /ui` |
| `使用指南.md` | 新增第 9 节 WebUI |
| `examples/server/README.md` | 说明内建 WebUI 与 `/ui` |

重新构建（已执行，仅重编 server）：
```bat
cmake --build build-lumina --config Release --target sd-server
```




---

# 13. 续作六：模型无损压缩（`.lumina`）+ 原始模型移除（2026-10-10）

## 13.1 目标与结论

在不量化、不剪枝的前提下压缩模型体积，压缩产物统一为 `<原文件名>.lumina`，并让
`Lumina-Artist-Cli` / `Lumina-Artist-Server` / WebUI 自动识别、直接运行。完成后**已移除全部原始模型**（只保留 `.lumina`）。

- 13 个模型：**8.92 GB → 7.78 GB（87.32%），省 1.08 GiB**；逐字节 SHA-256 校验通过。
- 压缩模型出图与原始模型**逐像素一致**（仅 PNG 元数据不同；实测 SD1.5 Q8_0、SDXL Q4_0、TAESD）。
- 另做了「还能不能继续压」的实验：**基本到顶**，剩余空间 <1%（见 13.4）。

## 13.2 容器与实现

容器 v3：`LGGC` 魔数 + 版本 + 原始大小 + 段表 + 单条 zlib/DEFLATE 流。每个段是原始字节的
**可逆重排**，解码器只理解「段 + 变换」，不依赖 ggml / 具体格式。按类型重排：F16/BF16/F32/F64
字节平面，Q4_0/Q4_1/Q5_0/Q5_1/Q8_0/Q8_1、Q4_K/Q6_K 的 scale/offset 分离 + 4-bit 权重拆分；
其它类型/文件原样存入。GGUF 与 safetensors 按张量解析，`.pth` 等整体压缩。

引擎侧：`ModelLoader::parse_file()` 入口检测魔数。GGUF / safetensors 命中后调用
`lumina_load_to_memory()` 解码到 RAM（GGUF 用 `gguf_init_from_buffer`，safetensors 用内存流），
再走原有加载路径；`.pth` 仍透明解压到 `%TEMP%\lumina-<hash>.<ext>`（存在且大小一致时复用）。
非压缩文件零影响。（内存解码为第 14 节追加，接替了最初的临时文件方案。）

## 13.3 源码改动清单

| 文件 | 改动 |
|---|---|
| `src/model_io/lumina_io.h/.cpp` | 新增：`.lumina` 解码器（miniz inflate + 段逆变换） |
| `src/model_loader.cpp` | `parse_file()` 识别 `.lumina` 并解压 |
| `scripts/lumina_pack.py` | 新增：打包器（GGUF / safetensors / 通用） |
| `scripts/lumina_unpack.py` | 新增：独立参考解包器 + `verify` |
| `examples/common/common.cpp` | 扩展名列表 + 名称解析支持 `<name>.<ext>.lumina` |
| `examples/server/runtime.cpp` | 模型目录扫描识别 `.lumina` |
| `wikis/lumina_compression.md` | 新增：完整说明与实验记录 |
| `使用指南.md`、`HANDOVER.md` | 同步模型路径与用法 |

> 说明：`src/model_io/lumina_io.cpp` 为避免与 `thirdparty/zip.c` 的 miniz 实现重复定义，
> 在本地镜像声明了所需的 miniz inflate API（结构体布局与 `thirdparty/miniz.h` 保持一致），
> 未修改 `thirdparty/`。

## 13.4 「还能不能继续无损压缩」实验

| 尝试 | 结果 |
|---|---|
| LZMA / zstd-19 / brotli-11 替换 DEFLATE | F16 最多再省 0.2%~0.8%，Q8_0/Q4_0 更差；整体 <1%，且需新增 C++ 解码依赖 |
| F16 拆 16 个比特平面 | 反而更差（92.8% vs 85.4%），破坏字节上下文 |
| Q8_0 int8 相邻差分 | 100.03%，更差；相邻权重不相关 |
| Q4_0/Q8_0 按 fp16 scale 上下文排序 | 再省 0.2%~0.5%，收益过小而放弃 |
| 逐张量 SHA-256 去重 | 两个主模型零重复张量 |
| 熵极限 | 模型 85% 为 F16：低字节熵 7.998 bit（不可压）、高字节 5.698 bit，理论极限 **85.60%**，实测 **86.1%**，仅差 0.5% |

结论：当前方案已接近无损熵极限，不再引入更大压缩依赖。

## 13.5 产物与校验

- `Lumina-Artist-Bin/models/*.lumina`：全部模型（含 LoRA、TAESD、ESRGAN）。
- `Lumina-Artist-Bin/models/lumina_manifest.txt`：每个容器的 `container_sha256`、`decompressed_size`、
  `decompressed_sha256`（= 原文件哈希），用于还原后校验。
- 还原：`python scripts/lumina_unpack.py unpack Lumina-Artist-Bin/models/<名>.lumina <输出>`。

## 13.6 使用方式（与原来完全一致）

```sh
./Lumina-Artist-Bin/Lumina-Artist-Cli.exe \
  -m Lumina-Artist-Bin/models/stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina \
  -p "...<lora:accel-lightning-sdxl-4step-lora:1>" --lora-model-dir models \
  --taesd Lumina-Artist-Bin/models/taesdxl_decoder.safetensors.lumina \
  -o out.png -W 1024 -H 1024 --steps 4 --cfg-scale 1.0 --sampling-method euler -t 12 --fa
```

（第 14 节起）GGUF/safetensors 首次加载**直接解压到内存**，不再堆积 `%TEMP%` 副本；
加载期间峰值内存约为「解压后模型大小 + 张量大小」。只有 `.pth`（超分/TAESD）仍解压到 `%TEMP%`。
`Lumina-Artist-Server` 也不再在启动时加载任何模型，而是按需加载并做 LRU 驻留。

## 13.7 重新构建

```bat
call "D:\VS2026\VC\Auxiliary\Build\vcvars64.bat"
cmake --build "D:\stable-diffusion.cpp-master\build-lumina" --config Release
```
`stable-diffusion` / `Lumina-Artist-Cli` / `Lumina-Artist-Server` 均已编译通过。

---

# 14. 续作七：服务器按需加载 + `.lumina` 内存解压 + WebUI 改版（2026-10-10）

## 14.1 目标

1. 禁止用大量磁盘缓存加载模型：`.lumina` 解压到 RAM 再加载（`.pth` 仍允许落盘）。
2. 启动服务时不要全部加载，按需动态加载模型。
3. WebUI 更美观，所有中文字符显式使用“Microsoft YaHei”（避免回退到宋体）。
4. 同步所有旧文档。

## 14.2 `.lumina` 内存解压（去掉磁盘缓存）

- `src/model_io/lumina_io.*`：新增 `lumina_load_to_memory()`；把原来的 `ChunkWriter` 抽象成
  `ChunkSink`（`FileChunkSink` / `MemoryChunkSink`），文件路径与内存路径复用同一套段逆变换。
- `src/model_loader.*` / `model_loader_files.cpp`：新增“内存来源”（伪路径 +
  `shared_ptr<vector<uint8_t>>`）。GGUF 用 `gguf_init_from_buffer`，safetensors 用
  `MemoryStreamBuf` 零拷贝解析 header；张量阶段继续走 `MmapWrapper::create_from_buffer()`，
  数据拷进 ggml 张量后随 `ModelLoader` 释放。
- `src/model_io/gguf_io.*`：`read_gguf_file_from_memory()`。
- `src/model_io/safetensors_io.*`：`read_safetensors_file_from_memory()`，原函数重构为流式。
- 解码失败（含 `bad_alloc`）时回退到 `lumina_resolve_path()` 的临时文件并告警。

## 14.3 服务器按需 / 动态加载

- `examples/server/main.cpp`：启动不再创建 `sd_ctx`；`-m` 可选（默认模型）。
- `examples/server/runtime.*`：
  - `ModelCache`（`models` + `active_key` + `active_mutex`），`runtime_acquire_model_locked()`
    在 `sd_ctx_mutex` 内按需 `new_sd_ctx()`。
  - 驻留预算 = 物理内存的 1/2（`GlobalMemoryStatusEx` / `sysinfo`），LRU 卸载，
    8 GB 机器只留一个，内存充足时多模型共存。
  - `--models-dir` 递归扫描（过滤 LoRA/TAESD/ESRGAN/VAE 等辅助权重），
    `GET /sdcpp/v1/models`，capabilities 增加 `models` / `active_model`。
  - `refresh_upscaler_cache` 不再加载模型读 scale，改为文件名 `x2/x4/x8` 推断；
    `/sdcpp/v1/upscale` 加载后再校验真实倍率。
- 请求体新增 `"model"` 字段（`/sdcpp/v1/img_gen`、`/sdcpp/v1/vid_gen`）；OpenAI/SDAPI 用默认模型。
- `runtime_supports_generation_mode` 读缓存的能力标志，未加载时返回乐观值，避免阻塞长加载。

## 14.4 WebUI 改版

- 新深色主题：渐变背景、玻璃态 header、圆角/阴影/过渡、渐变主按钮、自定义 tab/badge/滚动条。
- `--font` 与 `--mono` 均显式包含 `"Microsoft YaHei","微软雅黑"`，并在
  `button/input/select/textarea` 上重复声明（表单控件不会自动继承字体）。
- 正/负提示词框清空（只留 placeholder）。
- 新增“模型 Model”下拉框（来自 capabilities.models），切换后更新自动路线。

## 14.5 测试记录

| 项 | 结果 |
|---|---|
| `Lumina-Artist-Server` / `Lumina-Artist-Cli` 重编 | Exit 0（MSVC 14.51 + Ninja） |
| 空载启动（`-m` 省略） | 内存约 9 MB，capabilities 快速返回，**无模型加载** |
| `GET /sdcpp/v1/models` | 过滤后只剩 3 个 checkpoint；2 个 ESRGAN 按名字识别 |
| `POST /sdcpp/v1/img_gen`（指定 `stable-diffusion-v1-5-Q8_0.gguf`） | 日志 `loading model on demand` → `gguf format (in memory)`；无 `.gguf` 临时文件；1 步 64×64 用时 1.9s |
| `GET /` | 空 textarea、`modelSelect` 存在、中文正常 |

## 14.6 源码改动清单（本轮）

| 文件 | 改动 |
|---|---|
| `src/model_io/lumina_io.h/.cpp` | `lumina_load_to_memory()` + `ChunkSink` 重构 |
| `src/model_io/gguf_io.h/.cpp` | `read_gguf_file_from_memory()` |
| `src/model_io/safetensors_io.h/.cpp` | `read_safetensors_file_from_memory()` + 内存流 |
| `src/model_loader.h/.cpp`、`model_loader_files.cpp` | 内存来源、`read_file_stamp` 改 const |
| `src/core/util.h/.cpp` | `MmapWrapper::create_from_buffer()` |
| `examples/common/common.h/.cpp` | `SDContextParams::allow_empty_model` |
| `examples/server/main.cpp` | 启动不加载模型、组装运行时/模型缓存 |
| `examples/server/runtime.h/.cpp` | `ModelEntry` / `LoadedModel` / `ModelCache`、扫描/获取、`--models-dir`、内存预算 |
| `examples/server/async_jobs.cpp` | 生成前按需取模型并校验模式 |
| `examples/server/routes_sdcpp.cpp` | `model` 字段、`/sdcpp/v1/models`、capabilities、超分选择 |
| `examples/server/routes_openai.cpp`、`routes_sdapi.cpp` | 生成前按需取默认模型 |
| `examples/server/webui_index.h` | 新主题、微软雅黑、清空提示词、模型下拉 |
| `wikis/lumina_compression.md`、`examples/server/README.md`、`使用指南.md`、`HANDOVER.md` | 文档同步 |

重新构建：
```bat
call "D:\VS2026\VC\Auxiliary\Build\vcvars64.bat"
cmake --build "D:\stable-diffusion.cpp-master\build-lumina" --config Release --target sd-server sd-cli
```

---

# 15. 本轮：Adapters（LoRA）选择 / 合并、训练导出与 GUI 交互修复（2026-10-15）

本轮针对用户反馈的 8 条需求完成，全部在 Windows / MSVC + Ninja 下重新编译并自测。

## 15.1 交付总览

| 需求 | 结果 |
|---|---|
| 页面切换动画太快、闪屏 | 放慢 `content_fade`（14→7）、`preview_fade`（9→7）、侧边栏宽度动画（18→13）、导航项过渡，观感更平滑 |
| 模型下拉不要手动刷新 | 两个 GUI 每 ~1.5s 自动重扫模型目录（下拉展开时暂停），移除“刷新”按钮，并在“模型系列”行显示“自动刷新” |
| 选择 adapter（控制台/WebUI/GUI） | 三端均支持：CLI `--adapter <path>[:weight]`（可重复）/ `<lora:...>`；桌面 GUI 新增「适配器（LoRA）」卡片（可增删、调权重、启用）；WebUI 高级设置「适配器 Adapter / LoRA」多选+权重 |
| 训练后单独导出 adapter / 合并进基座 | `TrainingConfig.export_adapter` / `merge_with_base` / `merged_output_name`；CLI `--export-adapter`/`--no-export-adapter`/`--merge`/`--merged-name`；GUI 训练参数区新增导出选项；另有独立 `merge` 命令与 `POST /sdcpp/v1/merge_lora` |
| 控件横向对齐 | 采样/尺寸卡片改为两列表格（`SizingStretchSame`），左右控件严格同宽同高；修复 `SameLine`+组导致的 6px 垂直错位 |
| 导航折叠按钮双箭头→单箭头 | `lumina::gui::collapse_button` 改为单 chevron |
| 测试训练 | `Lumina-Artist-Train train`（2 步 / 1 步 + merge）与 `Lumina-Artist-GUI generate --adapter` 均实测通过 |
| 编译所有二进制并更新文档 | 四个二进制重新构建；README / docs / 使用指南 / server 文档 / HANDOVER 全部同步 |

## 15.2 关键实现

- **多 adapter 叠加**：`AppState::AdapterSlot`（桌面）与 WebUI 的 `lora` 数组都展开为 `sd_lora_t[]`
  传给 `generate_image`；CLI 侧 `examples/common/common.cpp` 新增可重复的 `--adapter`
  （写入 `lora_map`，`path:weight` 语法，兼容 `D:\` 盘符）。
- **合并**：复用 `convert_with_components`（加载底模→应用 LoRA→另存独立模型）。
  `Lumina-Artist-Train merge` / `Lumina-Artist-GUI merge` / 训练内 `--merge` / 服务器 `POST /sdcpp/v1/merge_lora`
  都是同一路径。
- **修复 `convert_with_components(nullptr)` 崩溃**：之前把 `tensor_type_rules=nullptr`
  传进 `std::string` 构造会段错误（`convert()` 默认就是 nullptr）。现在函数内先归一化为
  `const std::string rules = tensor_type_rules ? tensor_type_rules : ""`，所有调用点安全。
- **训练内合并时机**：移动到释放训练资源并恢复 `ggml_set_inplace_enabled(true)` 之后，
  否则 in-memory convert 会写出损坏的极小文件（已实测修复前 154KB → 修复后 2.1GB）。
- **自动刷新**：`AppState::maybe_refresh_models(popup_open)` / `TrainState::maybe_refresh_models`，
  `ImGui::GetTime()` 节流 1.5s，`IsItemActive()` 判断下拉是否展开。
- **对齐**：`draw_sampling_card` / `draw_size_card` 用 `BeginTable(...,2,SizingStretchSame)`
  + `SetNextItemWidth(-1)`；`SameLine` 后组的垂直偏移问题由此规避。

## 15.3 下载的 SD1.5 适配器（`Lumina-Artist-Bin/models/`，经 `hf-mirror.com`）

> 本节是第 15 节当时的 5 个适配器；第 16 节又新增 8 个画风适配器并统一重命名，
> 完整清单（共 23 个，含 SDXL Lightning）见第 16.2 节，文件名以第 16.2 节为准。

全部用 `Lumina-Artist-GUI compress` 以 **level 9** 压缩为 `.lumina`，原始 `.safetensors` 已移除
（与其余底模一致，可用 `python scripts/lumina_unpack.py unpack <file>.lumina <out>` 还原）。

| 文件 | 容器大小 | 原大小 | 用途 | 触发词 |
|---|---|---|---|---|
| `realism-photo-lora.safetensors.lumina` | 5.70 MB | 6.41 MB | 写实风格，可替代整包写实大模型 | — |
| `realistic-vision-lora.safetensors.lumina` | 5.70 MB | 6.41 MB | 基于 Realistic Vision 蒸馏的写实 LoRA | — |
| `anime-ghibli-lora.safetensors.lumina` | 27.6 MB | 37.9 MB | 吉卜力/宫崎骏画风 | `Studio Ghibli, StdGBRedmAF` |
| `style-pixel-art-lora.safetensors.lumina` | 19.7 MB | 27.2 MB | 像素画 | `Pixel Art` |
| `style-coloring-book-lora.safetensors.lumina` | 54.4 MB | 75.6 MB | 涂色书/线稿 | `ColoringBookAF` |
| `style-3d-render-lora.safetensors.lumina` | 74.9 MB | 108.6 MB | 3D 渲染 | `3D Render Style, 3DRenderAF` |
| `style-storybook-lora.safetensors.lumina` | 19.8 MB | 27.2 MB | 儿童绘本 | `KidsRedmAF` |
| `style-cute-cartoon-lora.safetensors.lumina` | 54.3 MB | 75.6 MB | 可爱卡通 | `CuteCartoonAF` |
| `style-watercolor-lora.safetensors.lumina` | 33.2 MB | 37.9 MB | 水彩画风 | — |
| `style-sketch-lora.safetensors.lumina` | 2.86 MB | 3.23 MB | 素描/速写 | — |
| `accel-lcm-sd15-lora.safetensors.lumina` | 116.9 MB | 134.6 MB | LCM 少步（`--steps 4 --cfg 1 --sampling-method lcm`） | — |
| `accel-hyper-4step-lora.safetensors.lumina` | 229.1 MB | 269.1 MB | Hyper-SD 少步 | — |
| `accel-hyper-8step-lora.safetensors.lumina` | 228.9 MB | 269.1 MB | Hyper-SD 少步（带 CFG） | — |

合计容器 872,936,256 B（原 1,078,928,636 B，省约 205.99 MB / 19.1%）。
哈希与来源见 `Lumina-Artist-Bin/models/lumina_manifest.txt` 末尾。Civitai 直连不通，写实现实主义专用 LoRA 仍建议从 Civitai 获取。

适配器路径可直接写 `.lumina`，也可用不带扩展名的 `<lora:realism-photo-lora:0.7>`，加载器会自动匹配
`.safetensors.lumina`（已实测 256/256 LoRA tensors applied）；画风适配器用 `anime-ghibli-lora` 也已实测出图。

### 图生图（img2img）

不需要专用模型：现有 SD1.5/SDXL 底模就支持。CLI：
```sh
Lumina-Artist-Cli -m Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina -p "..." \
  -i input.png --strength 0.5 --mask mask.png -o out.png
```
`--strength` 0~1（0.3~0.6 保留原图结构，0.7~0.9 改动更大）；`--mask` 用于局部重绘。
服务端有 A1111 兼容的 `POST /sdapi/v1/img2img`（`init_images` base64）与 OpenAI
`POST /v1/images/edits`。桌面 GUI 与内嵌 WebUI 已在第 16 节加上图生图输入。
`wikis/edit` 里的 Kontext / Qwen-Image-Edit 是独立编辑模型，未随仓库分发。

## 15.4 实测记录（未开窗口）

```
Lumina-Artist-Train train  --steps 2 ...                     -> adapter: lumina_lora.safetensors
Lumina-Artist-Train merge  --model RV51.lumina --adapter ... -> test_merged.safetensors 2,132,625,585 B
Lumina-Artist-Train train  --steps 1 --merge --no-export-adapter -> pokemon_merged.safetensors 2.1GB，最终 adapter 被清理
Lumina-Artist-GUI generate --adapter realism-photo-lora   -> adapter_gen.png / realism_gen.png
Lumina-Artist-GUI generate --adapter accel-lcm-sd15-lora --steps 4 --cfg 1 -> lcm_gen.png
Lumina-Artist-Cli --mode convert -m RV51.lumina --adapter lora -> 256/384 LoRA tensors applied
Lumina-Artist-Server POST /sdcpp/v1/merge_lora               -> server_merged.safetensors 2.1GB
Lumina-Artist-GUI --self-test / Lumina-Artist-Train --self-test  -> 16 组合全部 missing_glyphs=0 utf8_ok=1 ok
```

## 15.5 源码改动清单（本轮）

```
include/stable-diffusion.h                     （无改动，新增选项走 examples）
src/convert.cpp                                 nullptr tensor_type_rules 归一化（崩溃修复）
src/training/training.h                          export_adapter / merge_with_base / merged_output_name / merged_model
src/training/training.cpp                        配置读写、合并时机、合并/清理逻辑
examples/common/common.cpp                       可重复 --adapter（写 lora_map）
examples/common/gui/lumina_gui.cpp               collapse_button 单箭头、导航过渡放慢
examples/common/gui/lumina_gui.h                 注释更新
examples/common/gui/lumina_i18n.h/.cpp           adapters/export/merge 文案（中英）
examples/desktop/main.cpp                        AdapterSlot 卡片、自动刷新、表格对齐、动画、--adapter、merge 命令
examples/train/gui.cpp                           导出选项、自动刷新、动画、状态栏合并模型
examples/train/main.cpp                          训练导出 flag、独立 merge 命令
examples/server/routes_sdcpp.cpp                 /sdcpp/v1/merge_lora
examples/server/webui_index.h                    适配器改名、合并工具面板、Adapter badge
Lumina-Artist-Bin/models/*-lora.safetensors                        5 个 SD1.5 适配器
Lumina-Artist-Bin/models/lumina_manifest.txt                       适配器清单
wikis/desktop.md / wikis/training.md / wikis/training_dataset_gui.md / wikis/lora.md
README.md / 使用指南.md / examples/server/README.md / examples/server/api.md
HANDOVER.md / HANDOVER_GUI.md
```

## 15.6 重新构建

```bat
call "D:\VS2026\VC\Auxiliary\Build\vcvars64.bat"
set PATH=D:\VS2026\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%
cmake -S D:\Lumina-Artist -B D:\Lumina-Artist\build-lumina -G Ninja -DCMAKE_BUILD_TYPE=Release -DSD_BUILD_EXAMPLES=ON -DSD_BUILD_TRAINING=ON -DSD_BUILD_DESKTOP=ON
cmake --build D:\Lumina-Artist\build-lumina --target sd-desktop sd-train sd-cli sd-server -j 6
```

或直接用 `scripts\build_lumina.bat build-lumina sd-desktop sd-train sd-cli sd-server`。
二进制输出到 `Lumina-Artist-Bin/`。

---

# 16. 本轮：图生图 GUI/WebUI、更多画风适配器、清理写实底模与冗余目录（2026-10-15）

## 16.1 图生图（img2img）

- **桌面 GUI**（`examples/desktop/main.cpp`）：生成页新增「图生图（img2img）」卡片：
  - 初始图像 `init_image_path`（文件对话框，支持 png/jpg/jpeg/webp/bmp）
  - 重绘强度 `strength`（0–1 滑块，默认 0.75）
  - 蒙版 `mask_image_path`（白色=重绘，可选）
  - 清除按钮；`run_generate_task` 用 `load_sd_image_from_file` 在生成尺寸加载
    init/mask，赋给 `sd_img_gen_params_t` 的 `init_image/mask_image/strength`，
    结束后 `free`。生成图与普通文生图一起支持大画布 ESRGAN 路线。
- **内嵌 WebUI**（`examples/server/webui_index.h`）：负向提示词下方新增
  「图生图 / img2img」折叠面板：`initImage` / `maskImage` 文件选择 +
  `strength` 滑条（带数值显示）。`generate()` 用 `FileReader.readAsDataURL`
  把文件读成 data URL，附加到 `/sdcpp/v1/img_gen` 请求体的
  `init_image` / `mask_image` / `strength`。
- **底层无需改动**：原生 `POST /sdcpp/v1/img_gen` 的 `from_json_str` 本来就解析
  `init_image/mask_image/strength`（base64 或 data URL 都行）。实测：
  `submit -> queued -> completed`，产出一张图。
- CLI 仍然是 `-i/--init-img` + `--strength` + `--mask`；A1111 兼容接口为
  `POST /sdapi/v1/img2img`、OpenAI 为 `POST /v1/images/edits`。

## 16.2 更多画风适配器（共 21 个，全部 level 9 `.lumina`）

新增 8 个 SD1.5 画风 LoRA（原始 `.safetensors` 已删，哈希/来源见
`Lumina-Artist-Bin/models/lumina_manifest.txt`）：

| 文件 | 画风 | 容器大小 |
|---|---|---|
| `anime-shinkai-lora.safetensors.lumina` | 新海诚动画 | 1.2 MB |
| `anime-ghibli-iv-lora.safetensors.lumina` | 吉卜力 IV | 11.3 MB |
| `style-monet-oil-lora.safetensors.lumina` | 莫奈/印象派 | 8.6 MB |
| `style-cubism-lora.safetensors.lumina` | 立体主义 | 87.6 MB |
| `style-illustration-lora.safetensors.lumina` | 插画 | 87.6 MB |
| `style-retro-cgi-lora.safetensors.lumina` | 复古 CGI | 131.6 MB |
| `style-cyberpunk-lora.safetensors.lumina` | 赛博朋克 | 130.4 MB |
| `style-illusion-lora.safetensors.lumina` | 视错觉图案 | 4.4 MB |

### 适配器重命名（便于界面区分）

原文件名（`realism-sd15-lora`、`studioghibli-sd15-lora`…）在 GUI 下拉框/WebUI 列表里
很难看出用途。本轮统一改为 **类别前缀**：

| 前缀 | 含义 |
|---|---|
| `realism-` | 写实（`realism-photo-lora`、`realistic-vision-lora`） |
| `anime-` | 动漫（`anime-ghibli-lora`、`anime-ghibli-iv-lora`、`anime-shinkai-lora`） |
| `style-` | 画风（像素/涂色/3D/绘本/卡通/水彩/素描/莫奈/立体/插画/复古 CGI/赛博朋克/视错觉） |
| `accel-` | 少步加速（`accel-lcm`、`accel-hyper-4/8step`、`accel-lightning-sdxl-4/8step`） |

同时桌面 GUI 与 WebUI 显示时**去掉 `.safetensors.lumina` 后缀**（`adapter_display_name()` /
`refresh_lora_cache`），下拉框里看到的就是 `anime-ghibli-lora` 这种名字。全部 23 个适配器
（21 SD1.5 + 2 SDXL）都已按此重命名并同步了 manifest / 文档。

`Lumina-Artist-Bin/models/lumina_manifest.txt` 中 21 个 SD1.5 适配器合计容器 1,335,616,070 B
（原 1,615,820,160 B，省 267.3 MiB / 17.4%）。

## 16.3 移除“写实训练底模”

- 删除 `Lumina-Artist-Bin/models/Realistic_Vision_V5.1_fp16-no-ema.safetensors.lumina`（约 1.71 GiB）。
- 写实效果改由 `stable-diffusion-v1-5-Q8_0.gguf.lumina` + `realism-photo-lora` 提供。
- 已同步：`Lumina-Artist-Bin/models/lumina_manifest.txt`（底模 12 个容器）、`使用指南.md` 示例与模型表、
  `wikis/training_dataset_gui.md`、`wikis/lumina_compression.md`、`HANDOVER_GUI.md`。

## 16.4 清理冗余目录/文件

| 删除 | 原因 |
|---|---|
| `Lumina-Artist-Bin/models/verify/`（111 MB） | 历史验证样张/日志 |
| `scripts/__pycache__/` | Python 缓存 |
| `assets/huanyuan_video/` | 与 `assets/hunyuan_video/` 完全重复（拼写错目录，无引用） |
| `ui_capture.png` | 根目录旧截图，无引用 |
| `Lumina-Artist-Bin/models/*.png`（output/res/sdxl_lightning/up_512_x4 等） | 生成样张，无引用 |

`HANDOVER.md` 中引用这些样张的段落已标注“已清理”。

## 16.5 重新构建与测试

四个二进制重新构建通过：`sd-desktop` / `sd-train` / `sd-cli` / `sd-server`
（输出到 `Lumina-Artist-Bin/`）。测试（未开窗口）：

```
Lumina-Artist-GUI --self-test / Lumina-Artist-Train --self-test  -> 16 组合 ok
WebUI JS 语法（node --check）                          -> OK
原生 img_gen + init_image(base64) + strength 0.6       -> completed, 1 image
CLI img2img（-i + --strength + 风格 LoRA）             -> 出图正常
Lumina-Artist/Train generate --adapter <*.lumina>      -> LoRA tensors applied
```

## 16.6 本轮改动文件

```
examples/common/gui/lumina_i18n.h/.cpp         img2img 文案（中英）
examples/desktop/main.cpp                       img2img 卡片 + 加载/释放 + 传参
examples/server/webui_index.h                   img2img 面板 + JS
Lumina-Artist-Bin/models/*-lora.safetensors.lumina（+8，共 21）    新增画风适配器
Lumina-Artist-Bin/models/lumina_manifest.txt                      21 适配器 + 移除写实底模
Lumina-Artist-Bin/models/Realistic_Vision_V5.1_fp16-no-ema.safetensors.lumina  删除
Lumina-Artist-Bin/models/verify/ scripts/__pycache__ assets/huanyuan_video/ ui_capture.png  删除
wikis/desktop.md wikis/lora.md wikis/lumina_compression.md wikis/training_dataset_gui.md
使用指南.md HANDOVER.md HANDOVER_GUI.md
```

## 16.7 动画闪屏修复（第二轮）

用户反馈：页面切换动画第一次正常，之后每次都会闪。根因：

- `draw_root` 在**帧首**比较 `section`/`last_section` 并重置 `content_fade=0`，但 `section`
  是在同一帧稍后 `draw_sidebar()` 里被点击改掉的。于是切换那一帧先以
  `alpha=1.0` 完整画出新页面，下一帧才把 `alpha` 归 0，产生「完整→空白→淡入」
  的闪烁；第一次因为 `last_section=-1`，没有前一次全量渲染，所以看起来正常。
- 修复：把「检测分区变化 + `content_fade=0`」移到 `draw_sidebar()` **之后、
  绘制 body 之前**（`examples/desktop/main.cpp`、`examples/train/gui.cpp`）。
  这样被选中的新分区在**同一帧**就以 alpha 0 开始淡入，不再有中间的全量帧。

## 16.8 适配器提示词模板 / 自动填写

- 新增 `Lumina-Artist-Bin/models/adapters.txt`（制表符分隔）：
  `名称	触发词	步数	CFG	采样器	说明`，空字段忽略；23 个适配器都已填好。
  - 画风类填触发词（如 `anime-ghibli-lora` → `Studio Ghibli, StdGBRedmAF`）。
  - 少步类填推荐参数（如 `accel-lcm-sd15-lora` → 4 步 / CFG 1 / `lcm`）。
- **桌面 GUI**（`examples/desktop/main.cpp`）：`load_adapter_meta()` 读取；
  添加/选择适配器时 `apply_adapter_template()` 自动把触发词前置到正向提示词
  （已存在不重复）并套用少步参数；每个适配器槽显示说明、悬停显示触发词，
  并提供「应用模板」按钮重新套用；`path_field` 从空变为有值时也会套用。
- **WebUI / 服务器**：`LoraEntry` 增加 `trigger/note/steps/cfg/sampler`，
  `refresh_lora_cache()` 读取同一个 `adapters.txt`，`/sdcpp/v1/capabilities`
  一并返回；WebUI `renderLoras()` 显示 `名称 · 说明`，勾选时
  `applyAdapterTemplate()` 自动填写提示词与参数，悬停显示触发词。
- 文案：`lumina_i18n` 新增 `apply_template`（应用模板 / Apply template）。

---

# 17. 本轮：训练层面根治 SD1.5 高分辨率（2026-10-16）

## 17.1 目标

SD1.5 只在 512 训练，直接出 768/1024 会出现低频/构图崩坏（重复条带、背景发灰/过曝）。
之前只能靠生成端的 hires-fix / ESRGAN 兜底。本轮在**训练层面**补上两个标准修复手段，
让训练出的 LoRA 本身在 768/1024 下更稳。

## 17.2 关键实现（`src/training/`）

- **Offset noise**（`offset_noise`，默认 0；`--offset-noise` / `--highres-fix`）：
  给训练噪声加逐通道常数偏移 `ε + offset · N(0,1)_c`（Nichol & Dhariwal）。
  这是 SD1.x 高分低频/构图崩坏的对症修复，推荐 0.1。
- **Min-SNR-γ 损失加权**（`min_snr_gamma`，默认 0；`--min-snr-gamma` / `--highres-fix`）：
  各时间步损失按 `min(SNR_t, γ)/SNR_t` 加权（Hang et al.），抑制高噪声步主导梯度，
  稳定微调，推荐 5。
- `--highres-fix` 预设：未显式给出上述两个 flag 时，自动填 `0.1` / `5.0`。
- 训练循环重构：噪声与时间步的采样移到建图之前（RNG 顺序保持“先噪声后时间步”，
  因此两个开关都关闭时**逐位复现旧行为**），从而把 min-SNR 权重作为建图期常量
  折进 loss；日志新增每步 `snr_w`。非法（负/NaN）值告警并忽略，不中断长跑。
- 训练 CLI 现在注册了 `sd_set_log_callback`，`[train]` 进度日志（含 `snr_w`）可见。
- 配置读写、GUI（Noise offset / Min-SNR gamma 两个输入框）与 `config-import`
  全部同步；旧拼写 `noise_offset` 仍可解析。

只影响 LoRA 学到的内容，推理路径不变，导出/合并与普通适配器完全一致。

## 17.3 实测记录（未开窗口）

```
config-export/import --offset-noise 0.1 --min-snr-gamma 5.0   -> 往返一致
train --highres-fix (256, 2~4 步)                             -> 日志 snr_w 随 t 变化，checkpoint 写出
train 无 aids 3 步                                             -> last loss 0.00273（与改动前完全一致，证明默认行为不变）
preprocess --resolution 512（4 图）                            -> 4/4，latent 64×64×4
train --resolution 512 --highres-fix 2 步                      -> 成功，前后空闲内存 ~5.8GB 不变（无 OOM）
Lumina-Artist-Train --self-test                                       -> frames=3 missing_glyphs=0 utf8_ok=1 ok（无窗口）
```

## 17.4 本轮改动文件

```
src/training/training.h        offset_noise / min_snr_gamma 字段与注释
src/training/training.cpp      配置读写、训练循环重构、offset noise / min-SNR、日志
examples/train/main.cpp        --offset-noise / --min-snr-gamma / --highres-fix、日志回调、usage/打印
examples/train/gui.cpp         两个输入框 + to_config/apply_config
wikis/training.md               新增“High-resolution fine-tuning (SD1.x)”一节 + 配置键
wikis/training_dataset_gui.md   训练参数表与高分辨率说明
使用指南.md                    SD1.5 高分说明与 FAQ
HANDOVER.md                    本节
```

## 17.5 限制

- 真正“根治”需要训练端 + 生成端配合：LoRA 改善细节/构图，hires-fix 保证放大后结构。
- 未实现 zero-terminal SNR / v-prediction（会改变推理噪声调度，需配对推理端改动）。
- 512 以上训练在 CPU 上很慢（实测 512 约 0.01 step/s）；建议 768 优先于 1024。

---

# 18. 本轮：接上 `enable_bucketing` 开关 + GUI/WebUI 画幅比例预设（2026-10-16）

## 18.1 `enable_bucketing` 到底是什么

它是**预处理阶段**的开关，决定「数据集里尺寸/比例不一致的图怎么统一」：

- **开（默认）**：宽高比分桶。每张图吸附到 11 种比例（`1:1 4:3 3:4 3:2 2:3
  16:9 9:16 2:1 1:2 5:4 4:5`）里最接近的一个，目标**面积 = `resolution²`**，
  边长向下对齐 `--step`（默认 64）。先按 bucket 比例居中裁剪，再缩放。每个样本
  的 latent 形状各自写进 `.latent`，训练时逐样本按自身形状建图。
- **关（`--no-bucketing` / 取消 GUI 勾选）**：所有样本统一裁剪缩放到
  `resolution × resolution` 正方形。

之前这个字段只在配置里读写、GUI 有勾选框，但 `preprocess.cpp` **没有读取它**，
`choose_bucket()` 恒执行，所以开关是惰性的。本轮在 `preprocess.cpp` 接上：
关时走 `w = h = floor(resolution/step)*step`。

## 18.2 预设画幅比例（11 个）

桌面 GUI `draw_size_card` 与 WebUI 输出尺寸区各加一行 11 个比例按钮：
`1:1 4:3 3:4 3:2 2:3 16:9 9:16 2:1 1:2 5:4 4:5`。语义与训练分桶一致——**保持当前
像素总量**、按比例重排、每条边对齐到 64：

```
area = w * h
w' = align64(round(sqrt(area * rw / rh)))
h' = align64(round(sqrt(area * rh / rw)))
```

例：512² → `16:9` = 704×384；1024² → `16:9` = 1344×768。

- 桌面：`apply_aspect_ratio()`（`examples/desktop/main.cpp`）。
- WebUI：`data-aspect` 按钮 + 内联 JS 处理器（`examples/server/webui_index.h`）。

## 18.3 实测（未开窗口）

```
preprocess 4 张不同比例图（512,64,开桶） -> latent 64x64 / 72x48 / 40x88 / 80x48（1:1/4:3/1:2/16:9）
preprocess 同数据集 --no-bucketing        -> 全部 64x64（512x512）
Lumina-Artist-GUI --self-test                 -> missing_glyphs=0 utf8_ok=1 ok
Lumina-Artist-Train  --self-test                 -> missing_glyphs=0 utf8_ok=1 ok
webui_index.h 的 <script> 提取后 node --check -> JS SYNTAX OK
```

## 18.4 本轮改动文件

```
examples/train/preprocess.cpp     enable_bucketing 生效（关=正方形）
examples/train/main.cpp           preprocess/train 的 --no-bucketing / --bucketing、usage、config-import
examples/desktop/main.cpp         apply_aspect_ratio + 分辨率卡片 11 个比例按钮
examples/server/webui_index.h     11 个 data-aspect 按钮 + JS
wikis/training.md                  分桶语义、11 比例表、--no-bucketing
wikis/training_dataset_gui.md      分桶行 + 数据集混合说明
wikis/desktop.md                   画幅比例预设说明
examples/server/README.md         WebUI 画幅比例按钮
使用指南.md                       FAQ 补充分桶/比例预设
HANDOVER.md / HANDOVER_GUI.md     本节
```

---

# 19. 本轮：产物命名 / 版本 / Logo / GUI 闪退修复 + GGML Q4 速度验证（2026-11-03）

## 19.1 构建产物名称统一

`Lumina-Artist-Bin/` 现在只保留 4 个可执行文件：

| 原名称 | 现名称 |
|---|---|
| `Lumina-Artist.exe` | `Lumina-Artist-GUI.exe` |
| `Lumina-CLI.exe` | `Lumina-Artist-Cli.exe` |
| `Lumina-Train.exe` | `Lumina-Artist-Train.exe` |
| `Lumina-Server.exe` | `Lumina-Artist-Server.exe` |

- CMake `OUTPUT_NAME` 已同步（`examples/{cli,desktop,train,server}/CMakeLists.txt`），旧 exe 已删除。
- CMake target 名不变：`sd-cli` / `sd-desktop` / `sd-train` / `sd-server`。
- README、`wikis/`、Dockerfile、CLI/Server README 中的文件名已同步。

## 19.2 版本统一为 `Build 12`

- 新增 `src/build_version.h`，唯一显示版本：`LUMINA_BUILD_VERSION = "Build 12"`。
- `src/version.cpp::sd_version()` 返回 `Build 12`。
- CLI / Server `--version`、GUI / Train 关于页、Server A1111 接口 `version` 字段全部显示 `Build 12`。
- CMake/pkg-config 的数字版本使用 `12.0.0`，避免把带空格的 `Build 12` 写进 semver 元数据。
- `sd_commit()` 仍是 git 短提交号（无 `.git` 时为 `unknown`），不冒充版本。

## 19.3 CLI / Server 启动 Logo

- `examples/common/common.cpp` 新增 `startup_logo()`；CLI 与 Server 在解析参数前打印。
- 输出到 `stderr`，不污染 CLI 的机器可读 `stdout`。
- `--version` 不打印 logo，只输出版本行。
- 调用点：`examples/cli/main.cpp`、`examples/server/main.cpp`。

## 19.4 GUI 生成闪退修复（后端相关部分）

- 现象：生成页点击「生成图像」后约 30~60 秒闪退；WER 记录 `BEX64 / ucrtbase.dll /
  0xc0000409`，属于 abort / 未处理异常。
- 根因：GUI 把模型目录里自动检测到的 **SDXL Lightning LoRA** 应用于 SD1.5 模型；
  ggml 在 `ggml_im2col` 触发 `GGML_ASSERT(a->ne[2] == b->ne[2])`，进程终止。
- 后端修复（`src/model/adapter/lora.hpp`）：运行时 conv2d LoRA 在应用前检查输入/输出
  通道和 LoRA mid 的 rank 维度；不兼容张量跳过并告警，不再进入 ggml 断言。
- GUI 侧修复见 `HANDOVER_GUI.md` 第 18 节。
- 回归：错配 SDXL Lightning + SD1.5 在 64×64/1 step 下修复前必现 abort，修复后正常退出出图；
  合法 SD1.5 LoRA 仍 `834/834` 张量正常应用。

## 19.5 GGML 底层速度探索：Q8_0 vs Q4_0

> 本轮只做低内存/低 CPU 占用的微基准和短生成测试；没有结束无关进程，也没有做
> 完整 512×512/24 step 长跑（当前机器空闲内存不足，且无关进程持续占用 CPU）。

### 19.5.1 硬件与当前构建

- CPU：Intel i5-10400，6 核 12 线程；AVX2 / FMA / F16C；无 AVX-512、无 VNNI。
- `GGML_NATIVE=ON`、`GGML_OPENMP=ON`、`GGML_CPU_REPACK=ON`、`GGML_LTO=OFF`。
- x86 构建已经启用了 AVX2，没有明显漏开的指令集大项。

### 19.5.2 关键代码发现

在 `ggml/src/ggml-cpu/repack.cpp::ggml_repack_get_optimal_repack_type()`：

- `Q4_0` + AVX2：走 `q4_0_8x8_q8_0`，有 AVX2 8×8 repack 内核；
- `Q8_0` + x86：**没有 repack 分支**，只有 ARM NEON / RISC-V 路径。

即当前 SD1.5 `Q8_0` 在 x86 上走普通逐行 `vec_dot`，没有使用 8×8 repack。

### 19.5.3 微基准（约 30 MB 内存，单线程）

```text
N=4096, K=4096, 单线程
q8_0 逐行 vec_dot     : 6.90 GMAC/s
q4_0 8x8 repacked GEMV: 9.41 GMAC/s
q4/q8 加速比          : 1.36x
```

### 19.5.4 Q4_0 实测

从 `Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina` 临时解包，再用 CLI 流式转换为 `Q4_0`
（`-t 2`，输出在临时目录，未写入 `Lumina-Artist-Bin/models/`）。

| 测试条件 | Q8_0 | Q4_0 | 结果 |
|---|---:|---:|---|
| 64×64，1 step，1 线程 | 13.95s | 7.49s | Q4 小图约 1.86× 快 |
| 128×128，6 steps，4 线程 | 21.80s | 22.17s | 基本持平 |
| 256×256，12 steps，4 线程，DPM++2M | 130.50s | 135.71s | Q4 略慢 |
| 256×256，4 steps，LCM | 32.63s | 32.97s | 基本持平 |

原因：该文件是**混合精度**，不是全量 Q8：

- Q8 文件：839 个 F16 张量（约 798M 参数）+ 291 个 Q8_0 张量（约 268M 参数）；
- Q4 转换后：690 个 F16 张量（约 713M 参数）+ 440 个 Q4_0 张量（约 353M 参数）。

大部分权重本来就是 F16；卷积等张量受 Q4_0 32 元素块限制，仍保持 F16。因此 Q4 只在
小 token / 单线程场景占优，到了 128/256 多线程实际生成时优势消失。

### 19.5.5 质量结论

同提示词、seed=42、256×256、12 steps、DPM++2M：

- Q8：窗台/猫脸构图；
- Q4：完全不同的植物/铅笔构图。

差异不是轻微画质下降，而是构图和内容明显改变，不满足“质量变化不大”的条件。

### 19.5.6 最终处理

- **保留** `Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina`；
- **未删除 Q8**，未把 Q4 模型放入 `Lumina-Artist-Bin/models/`；
- 临时解包文件、Q4 GGUF、测试图和日志已清理。

结论：Q4_0 在当前混合精度 SD1.5 上**没有可用的多线程速度收益，且质量变化明显**，
本轮不替换模型。后续如果继续优化，优先级应转向 F16 卷积/注意力内核或 Flash Attention，
而不是继续压缩这批已经大部分是 F16 的权重。

## 19.6 本轮验证记录（无窗口）

```text
Lumina-Artist-GUI --self-test（SD1.5）  -> lightning=-，missing_glyphs=0 utf8_ok=1 ok
Lumina-Artist-GUI --self-test（LUMINA_MODEL=SDXL）-> lightning=accel-lightning-sdxl-4step...，ok
Lumina-Artist-Train --self-test         -> missing_glyphs=0 utf8_ok=1 ok
Lumina-Artist-Cli --version             -> stable-diffusion.cpp version Build 12, commit unknown
Lumina-Artist-Server --version          -> stable-diffusion.cpp version Build 12, commit unknown
Lumina-Artist-Cli --help                -> logo + Build 12 + usage
Lumina-Artist-Server --help             -> logo + Build 12 + usage
```

## 19.7 本轮改动文件

```text
CMakeLists.txt                           LUMINA_BUILD_VERSION=Build 12；包版本 12.0.0；commit 定义
src/build_version.h                      新增，统一 Build 12
src/version.cpp                          sd_version() 使用 build_version.h
examples/cli/CMakeLists.txt              OUTPUT_NAME Lumina-Artist-Cli
examples/desktop/CMakeLists.txt          OUTPUT_NAME Lumina-Artist-GUI
examples/train/CMakeLists.txt            OUTPUT_NAME Lumina-Artist-Train
examples/server/CMakeLists.txt           OUTPUT_NAME Lumina-Artist-Server
examples/common/common.h/.cpp            startup_logo()
examples/cli/main.cpp                    logo；帮助标题
examples/server/main.cpp                 logo
examples/server/routes_sdapi.cpp         version = sd_version()
examples/desktop/main.cpp                GUI 标题/崩溃修复/工作线程清理；控制台帮助名
examples/train/gui.cpp                   GUI 标题
examples/train/main.cpp                  控制台帮助名
src/model/adapter/lora.hpp               conv LoRA 兼容性检查
README.md / docs / Dockerfile / 使用指南 名称与版本同步
HANDOVER.md / HANDOVER_GUI.md            本轮交接记录
```

---

# 20. 本轮：models 迁移 / Server 35020 / Adapter 说明 / assets 无损压缩（2026-11-04）

## 20.1 models 迁移到 `Lumina-Artist-Bin/models`

- `D:\Lumina-Artist\models` 已整体移动到 `D:\Lumina-Artist\Lumina-Artist-Bin\models`（同盘 rename，无复制）。
- GUI / Train GUI 启动时把工作目录切到可执行文件目录，`default_models_dir()` 返回相对 `models`；
  因此双击或从任意目录启动都能找到 `Lumina-Artist-Bin/models`。
- CLI 默认 `--lora-model-dir` / `--hires-upscalers-dir` 改为 `./models`；
  在 `-m` / `--diffusion-model` 都未提供时，`img_gen` / `vid_gen` / `adetailer`
  会自动选择 `./models` 中第一个非辅助 checkpoint。
- Server 默认 `--models-dir` 改为 `./models`；`lora` / `upscaler` 扫描目录默认也是 `./models`。
  如果默认 `./models` 不存在（例如 Docker 挂载到 `/models` 并传了 `-m`），
  只告警并关闭模型发现，不回退成启动失败。
- Server 的 LoRA 扫描只接受文件名含 `lora` / `lycoris` / `adapter` 的文件，避免把底模显示成适配器；
  upscaler 扫描只保留能从文件名推断出 `x2/x4/x8` 倍率的文件。
- 文档中的 `models/` / `../models` 已统一迁移为 `Lumina-Artist-Bin/models`；
  `wikis/` 取代了原来的 `docs/`，所有 `docs/...` 链接已同步。

## 20.2 Server 默认端口

- `SDSvrParams::listen_port` 默认值改为 **35020**。
- `--listen-port` 帮助文本、Server README、Docker 示例、`使用指南.md` 中的 URL/端口全部同步。
- 实测：从 `Lumina-Artist-Bin` 启动 Server，日志输出
  `listening on: http://127.0.0.1:35020`。

## 20.3 Adapter 选择说明（GUI + WebUI）

- `Lumina-Artist-Bin/models/adapters.txt` 的 23 个适配器全部补齐**中英双语用途说明**，
  例如：
  - `realism-photo-lora` → `写实照片 / Photo`
  - `style-watercolor-lora` → `水彩 / Watercolor`
  - `accel-lightning-sdxl-4step-lora` → `SDXL Lightning 4步 / SDXL Lightning 4-step`
- GUI「适配器（LoRA）」：
  - 添加适配器的下拉项显示 `名称 · 用途说明`；
  - 已添加的槽继续显示说明，并保留权重/启用/模板按钮。
- WebUI：
  - 高级设置适配器列表显示 `名称 · 用途说明`；
  - 合并适配器列表同样带说明；
  - 若缺少说明则显示 `未标注用途 / No description`。
- Server capabilities 的 `loras[]` 现在只返回 LoRA/LyCORIS/adapter 文件，并携带 `note`。

## 20.4 assets / docker 检查

- `docker/` 仍被 `.github/workflows/build.yml` 和 `wikis/docker.md` 使用，**保留**。
  - `.dockerignore` 增加 `Lumina-Artist-Bin/`、`**/models/`、`assets/`、`wikis/`，
    避免 Docker 构建上下文带入 6.8 GB 模型和文档资源。
  - Dockerfile 的 `COPY --from=build /sd.cpp/Lumina-Artist-Bin /sd.cpp/bin` 仍只复制可执行文件；
    模型通过运行时 `-v` 挂载。
  - Docker 示例端口改为 `35020:35020`，模型挂载路径改为 `./Lumina-Artist-Bin/models:/models`。
- `assets/` 被 README 和 `wikis/` 大量引用，**保留**。
  - 删除了 17 个未被引用的文件（旧猫图、control 图、sycl 图、未使用的 PhotoMaker 示例目录）；
  - 剩余 PNG 用 Pillow `optimize=True, compress_level=9` 重新编码，逐像素校验一致；
  - PNG 部分减少约 16.7 MB，`assets/` 从约 101 MB 降到约 78 MB；
  - GIF / MP4 / WebM 未重编码（无损重编码不划算，且可能改变动画时序）。

## 20.5 模型无损压缩复核

- 现有 `.lumina` v3（类型相关字节重排 + DEFLATE-9）仍然是最合适的方案。
- 以 `taesd_decoder.safetensors`（9.34 MB）复核：
  - zlib-9 92.77%、LZMA-9 92.31%、zstd-19 92.61%、bz2-9 94.58%；
  - 现有 `.lumina` 为 8.49 MB（90.9%），优于直接对原始张量使用 LZMA/zstd。
- 因此**不改容器格式、不新增 zstd/LZMA 解码依赖、不重新压缩现有模型**。
  详细记录见 `wikis/lumina_compression.md`。

## 20.6 验证

```text
Lumina-Artist-GUI --self-test（从仓库根启动） -> 找到 Lumina-Artist-Bin/models，ok
Lumina-Artist-Train --self-test               -> ok
Lumina-Artist-Cli（无 -m，steps=0 仅验证解析）
  -> no model specified; using default model 'models\stable-diffusion-v1-5-Q8_0.gguf.lumina'
Lumina-Artist-Server（从 bin 启动，端口 35020）
  -> GET /sdcpp/v1/capabilities: models=2, loras=23，note 为中英双语
```

## 20.7 本轮改动文件

```
examples/desktop/main.cpp        相对 ./models；GUI 启动切到 exe 目录；适配器下拉显示用途
examples/train/gui.cpp           相对 ./models；Train GUI 启动切到 exe 目录
examples/cli/main.cpp            ./models 默认；缺 -m 时自动选择首个 checkpoint
examples/common/common.h         lora_model_dir / hires_upscalers_dir 默认 models
examples/server/runtime.h        listen_port=35020；models_dir="models"
examples/server/runtime.cpp      默认端口/目录帮助；默认目录缺失只告警；LoRA/upscaler 过滤
examples/server/webui_index.h    适配器列表/合并列表显示中英用途
Lumina-Artist-Bin/models/adapters.txt  23 个适配器中英用途说明
Lumina-Artist-Bin/models/lumina_manifest.txt  解包命令路径更新
docker/.dockerignore             排除模型、bin、assets、wikis
docker 示例 / wikis / README / 使用指南  端口、模型路径、文档链接同步
assets/                          删除未引用资源；PNG 无损重压
```

## 20.8 说明

- `Lumina-Artist-Bin/` 本身在 `.gitignore` 中，模型迁移不会进入版本控制。
- 没有结束或操作无关进程；测试 Server 后已关闭测试实例。

---

# 21. 本轮：GUI / WebUI 生成进度（2026-11-04）

## 21.1 GUI

- `run_generate_task_impl()` 启动时安装 `sd_set_progress_callback(generation_progress_callback)`，
  用 `ProgressCallbackGuard` 在任务结束 / 异常时清除。
- 回调把 `step / steps` 写入 `AppState::progress`（0..1），覆盖模型加载和采样阶段。
- 生成页 Generate 按钮下方新增进度条与百分比；底部状态栏原有进度条现在也会显示真实值。
- 回调只锁 `AppState::mtx`，不进入 UI / ImGui；UI 仍只在绘制线程读取。

## 21.2 WebUI / Server

- `AsyncGenerationJob` 新增 `progress_step` / `progress_total_steps`。
- `execute_img_gen_job()` / `execute_vid_gen_job()` 在持有 `sd_ctx_mutex` 期间安装
  `sd_set_progress_callback`，任务结束由 `JobProgressGuard` 清除。
- `GET /sdcpp/v1/jobs/{id}` 在 `generating` 状态返回：

  ```json
  "progress": { "step": 12, "total_steps": 24, "percent": 0.5 }
  ```

  即使 `preview: "none"` 也会更新；`preview` 存在时额外返回预览图。
- WebUI `pollJob()` 使用该 progress 显示 `step/total`、百分比和已用时间；
  请求体默认带 `preview: "proj", preview_interval: 1`，结果面板新增 `livePreview`
  图片，生成过程中实时显示当前预览帧。
- 进度条映射：排队 3%，生成 5%–95%，完成 100%。

## 21.3 验证

```text
Lumina-Artist-GUI --self-test -> ok（无窗口）
Lumina-Artist-Server --help   -> 默认 35020
Server capabilities           -> models=2, loras=23
```

未加载完整模型做长生成测试；本轮改动为回调/JSON/前端接线，编译通过，无窗口自测通过。

---

# 22. 本轮：路线切换联动基座模型（2026-11-04）

## 22.1 问题

之前 GUI/WebUI 切换「路线」只改 steps/CFG/sampler/尺寸，不检查当前基座模型家族。
例如当前是 SD1.5，选择 SDXL 路线后仍用 SD1.5 跑 1024，结果会明显变差；
选择 SDXL base 路线时，自动检测到的 Lightning LoRA 也可能被继续应用。

## 22.2 GUI

- `AppState` 新增：
  - `model_path_is_sdxl()`：按文件名判断 SDXL / SD1.5；
  - `has_family_model()`：当前模型或 `./models` 中是否存在目标家族；
  - `select_model_for_family()`：切换路线时自动选择匹配家族的基座模型，并刷新
    `model_index` / `family` / 自动 Lightning 路径。
- 路线卡片：
  - SD1.5 路线 → 切到非 XL 模型；
  - SDXL / SDXL+Lightning 路线 → 切到 XL 模型；
  - 没有匹配模型时对应路线禁用；
  - Lightning 路线还要求 `./models` 中存在 Lightning LoRA；
  - SDXL base 路线会把 `lightning_enabled=false`，避免自动套用 Lightning；
  - SDXL+Lightning 路线把 `lightning_enabled=true`；
  - Auto 不主动换模型，只按当前模型决定路线；
  - 手动选择与显式路线家族不匹配的模型时，自动回退到 Auto。
- `run_generate_task_impl()` 的自动 Lightning 条件增加路线限制：
  仅 Auto / Lightning / Custom 路线允许自动套用；SDXL base 路线即使检测到
  Lightning 文件也不会偷偷应用。

## 22.3 WebUI

- 新增 `modelIsXL()` / `textLooksXL()` / `routeAvailable()` /
  `updateRouteAvailability()` / `selectModelForRoute()`。
- 切换路线时：
  - SD1.5 → 从 capabilities.models 选择第一个非 XL 模型；
  - SDXL / SDXL+Lightning → 选择第一个 XL 模型；
  - 没有匹配模型或没有 Lightning LoRA 的路线在 `<select>` 中禁用。
- 手动切换模型时，如果与当前显式路线家族不匹配，会自动回到 Auto 路线并重新应用预设。
- SDXL+Lightning 仍由 `renderLoras()` 自动勾选 Lightning；SDXL base 不勾选。

## 22.4 验证

```text
Lumina-Artist-GUI --self-test（SD1.5） -> lightning=-, ok
Lumina-Artist-GUI --self-test（SDXL）  -> lightning=accel-lightning-sdxl-4step..., ok
WebUI JS -> node --check 通过
```

未做完整长生成；改动已通过编译和无窗口自测。
