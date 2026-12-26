# 交接文档：Lumina-Artist 桌面 GUI 开发（Lumina-Artist / Lumina-Artist-Train）
> **2026-11-11 适配器审计：** 本机删除 3 个失效适配器（`realism-photo`、`style-cubism`、`style-illustration`），当前为 20 个；本文下文中的 23 个是审计前的历史记录，当前状态以 `README.md` 为准。
>
> **2026-11-11 低内存开关：** 模型卡片新增 TAESD 与 VAE 分块开关；见 README 的“低内存模式”。当前适配器为审计后的 20 个，历史 23 个记录仅用于追溯。

> 本文件面向接手的下一位维护者，记录 2026-10 这一轮「桌面 GUI 建设、三列改版与 LoRA 训练修复」
> 做了什么、代码在哪、如何构建与测试。原本遗留的 LoRA 训练后端问题已在第二轮修复。
>
> 历史部署/模型压缩/WebUI 等内容见根目录 `HANDOVER.md`；使用手册见 `使用指南.md`。

---

## 0. 一句话速览

- 在 Dear ImGui + Direct3D 11 框架上，把 `Lumina-Artist-GUI.exe`（生成/压缩）做成卡片式
  中文/英文、深/浅色自适应界面；给 `Lumina-Artist-Train.exe` 新增同风格 GUI（训练/数据集/配置）。
- **第二轮（三列改版）**：两个程序统一为「导航栏 / 参数栏 / 结果栏」三列布局，
  左侧是可折叠图标侧边栏（矢量绘制图标、语言/主题选择器固定在底部），
  右侧 `Lumina-Artist` 显示生成图、`Lumina-Artist-Train` 显示进度与 loss 曲线。
- **第二轮（训练修复）**：补全 ggml autograd，`Lumina-Artist-Train train` 现已可在 CPU 上完成
  前向+反向+保存；并新增 GUI/共享的「预处理缓存」按钮。
- 复现了 WebUI 的「预设路线 + 分辨率策略（大画布 ESRGAN 超分）」。
- 修复：高 DPI 下界面发糊、中文缺字（“？览”）、文件对话框标题乱码、模型目录找不到、
  文字截断。
- 二进制输出名统一为 `Lumina-Artist-GUI.exe` / `Lumina-Artist-Train.exe` / `Lumina-Artist-Cli.exe` /
  `Lumina-Artist-Server.exe`（CMake target 名仍是 `sd-desktop` 等）。
- 清理了多余编译目录（`build-win-cpu`、`build-win-variants`），只保留 `build-lumina`；
  可执行文件输出到仓库根的 `Lumina-Artist-Bin/`。
- **第三轮（交互修复）**：侧边栏折叠按钮改为矢量双箭头图标（第四轮又改为单箭头，见 14.4）；修复底部语言/主题
  控件被挤出侧边栏；压缩级别范围改为正确的 1–9（miniz deflate）；主题色
  （accent）改为跟随 Windows 系统主题色；二进制输出目录改为 `Lumina-Artist-Bin/`。
- **第三轮（动画）**：导航项悬停/选中平滑过渡（`ImGuiStorage` + `damp`）、侧边栏
  折叠宽度动画、分区切换内容淡入、生成图淡入预览；均基于 `DeltaTime` 帧率无关。
- **第四轮（交互/适配器，见第 14 节）**：模型下拉自动刷新、控件改为两列表格对齐、
  折叠按钮单箭头、生成页「适配器（LoRA）」卡片、训练「训练后导出（单独导出/合并）」选项。
- **第五轮（图生图/模板/动画修复，见第 15 节）**：生成页「图生图（img2img）」卡片；
  适配器按用途重命名（`realism-`/`anime-`/`style-`/`accel-`）并在界面显示简称；
  `Lumina-Artist-Bin/models/adapters.txt` 提示词模板自动填写；修复页面切换后续闪屏。
- **第八轮（窗口命名/闪退修复，见第 18 节）**：GUI 窗口、侧边栏、关于页显示
  `Lumina Artist GUI` / `Lumina Artist Train`（界面内不带横杠，exe 仍保留连字符）；
  修复 SD1.5 自动套用 SDXL Lightning LoRA 导致的生成闪退，并给生成线程加异常兜底。
- **第九轮（模型目录/适配器说明，见第 19 节）**：`models/` 移入
  `Lumina-Artist-Bin/models/`，GUI 默认使用相对 `./models`；适配器下拉和 WebUI
  列表显示中英双语用途说明。
- **第十轮（生成进度，见第 20 节）**：GUI 生成页和状态栏显示真实采样/加载进度；
  WebUI 显示 `step/total`、百分比和实时预览图。
- **第十一轮（路线联动模型，见第 21 节）**：选择 SD1.5/SDXL/Lightning 路线时
  自动切换匹配家族的基座模型；无匹配模型的路线禁用，SDXL base 不自动套 Lightning。

---

## 1. 交付物与目录

| 项目 | 路径 | 说明 |
|---|---|---|
| 当前二进制 | `Lumina-Artist-Bin/` | `Lumina-Artist-GUI.exe` / `Lumina-Artist-Train.exe` / `Lumina-Artist-Cli.exe` / `Lumina-Artist-Server.exe` |
| 共享 GUI 模块 | `examples/common/gui/` | i18n / 主题 / 窗口宿主 / 侧边栏控件 + 无窗口自测 |
| Artist 主程序 | `examples/desktop/main.cpp` | 生成/压缩/关于 三列界面 |
| Train 主程序 | `examples/train/main.cpp` + `examples/train/gui.{h,cpp}` + `preprocess.{h,cpp}` | 无参数进 GUI，有参数走 CLI |
| 测试数据集 | `D:\A-Dataset\pokemon`、`D:\A-Dataset\pokemon8` | 见第 8 节 |
| 文档 | `wikis/desktop.md`、`wikis/training.md`、`wikis/training_dataset_gui.md`、`README.md` | 已同步本轮改动 |

已删除的目录（用户要求清理）：`build-win-cpu/`、`build-win-variants/`（含其旧 zip）。
**请勿误删** `build-lumina/`、`Lumina-Artist-Bin/models/`、`src/`、`ggml/`、`thirdparty/`。

---

## 2. 运行方式

### GUI
- `Lumina-Artist-GUI.exe` 无参数 → 桌面界面；有参数 → 控制台 CLI。
- `Lumina-Artist-Train.exe` 无参数 → 桌面界面；有参数 → 控制台 CLI。
- 两者都是**控制台子系统**，进 GUI 时会自动隐藏控制台窗口。

### CLI（均保留）
```sh
Lumina-Artist-GUI --help
Lumina-Artist-Train  --help
Lumina-Artist-Train  scan       D:\A-Dataset\pokemon
Lumina-Artist-Train  preprocess --model Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina \
                          --dataset D:\A-Dataset\pokemon8 --resolution 256 --threads 6
Lumina-Artist-GUI generate   --model ... --prompt "..."
Lumina-Artist-GUI compress   input.safetensors output.lumina 6
```

### 无窗口自测（本轮主要验证手段）
```sh
Lumina-Artist-GUI --self-test
Lumina-Artist-Train  --self-test
```
自测会：初始化语言/主题/字体/全部控件，在内存中渲染 3 帧，校验字形覆盖与 UTF-8 往返，
**不创建窗口、不创建 GPU 设备**。退出码 0 = 通过。

可用环境变量：

| 变量 | 作用 |
|---|---|
| `LUMINA_LANG` | `en` / `zh` 强制界面语言 |
| `LUMINA_THEME` | `system` / `light` / `dark` 强制配色 |
| `LUMINA_UI_TAB` | 指定选中的侧边栏分区下标（用于验证非默认分区） |
| `LUMINA_MODELS_DIR` | 覆盖模型目录（自动发现失败时用） |
| `LUMINA_MODEL` | 仅自测用：强制使用某模型路径来验证路线识别 |

自测输出示例：
```
[route] family=sd15 route=0 preset=0 native=512 upscaler=RealESRGAN_x4plus.pth.lumina lightning=accel-lightning-sdxl-4step-lora.safetensors.lumina
[ui-self-test] lang=zh theme=system atlas=2048x4096 frames=3 vertices=5308 cmd_lists=22 missing_glyphs=0 utf8_ok=1 -> ok
```

---

## 3. 共享 GUI 模块（`examples/common/gui/`）

| 文件 | 职责 |
|---|---|
| `lumina_i18n.h/.cpp` | 语言枚举、字符串表、系统语言探测、`LUMINA_LANG` 覆盖、`LUMINA_MODELS_DIR` 无关 |
| `lumina_theme.h/.cpp` | `ThemeMode{System,Light,Dark}`、读注册表 `AppsUseLightTheme`、两套配色与统一 metrics |
| `lumina_gui.h/.cpp` | Win32+DX11 宿主、字体、DPI、拖放、Unicode 文件对话框、预览纹理、共享控件、无窗口自测 |

关键 API：
- `lumina::gui::run(App)`：拥有窗口/交换链/ImGui 上下文，每帧调用 `app.draw`；处理
  `WM_SIZE`、`WM_SETTINGCHANGE`/`WM_THEMECHANGED`（主题实时跟随）、字体热重载、拖放。
- `lumina::gui::run_self_test(App, frames, verbose)`：无窗口渲染与校验。
- `lumina::gui::set_ui_lang()` / `set_theme_mode()` / `theme_mode()` / `requested_tab()`。
- 控件：`ui_scale()`、`accent_button()`、`path_field()`（输入框+浏览按钮）。
- 侧边栏：`nav_item(label, NavIcon, selected, collapsed)`（矢量绘制图标 + 选中高亮 +
  折叠图标栏/悬停提示）、`sidebar_width(collapsed)`。图标用 `ImDrawList` 画，不依赖符号字体。
- `PreviewTexture`：把生成的 RGBA 上传为 DX11 纹理；无设备时自动降级（自测安全）。

字符串表是「一个 `Strings` 结构体 + 两套实例」：漏翻译会编译失败；自测会遍历该结构体
逐字符检查字体是否覆盖。

---

## 4. 多语言

- 启动时 `detect_lang()`：优先 `LUMINA_LANG`，否则 Windows UI 语言，中文系统→简体中文，
  其他→英文。
- 侧边栏可手动切换；切换后下一帧重载字体图集。
- 字体（中文）：`msyh.ttc` 等，**完整 CJK 区间 + 箭头/符号 + 当前所有界面字符串**，
  避免“预”(U+9884)、 “→” 等缺字。英文用 `segoeui.ttf`。

## 5. 主题与清晰度（“糊”的修复）

- **根因**：进程未声明 DPI 感知，Windows 会整体位图拉伸窗口。
  修复：宿主启动时 `ImGui_ImplWin32_EnableDpiAwareness()`。
- 字体按 `round(18 * dpi_scale)` 取整数像素，`PixelSnapH=true`、单次过采样，避免分数缩放重采样。
- 主题默认跟随系统（注册表），并响应系统主题变化（含原生标题栏 `DwmSetWindowAttribute`）。
- 中文图集约 2048×4096（约 33MB）；英文 512×64。

## 6. 生成路线与分辨率策略（对齐 WebUI）

在 `Lumina-Artist` 的 **路线/生成策略** 卡片实现：

| 路线 | 步数 | CFG | 采样器 | 原生尺寸 |
|---|---|---|---|---|
| SD1.5 | 24 | 7.0 | dpm++2m | 512 |
| SDXL | 25 | 7.0 | dpm++2m | 1024 |
| SDXL + Lightning | 4 | 1.0 | euler | 1024 |

- **Auto**：按模型名（含 `xl`/`sdxl`）与是否检出 Lightning LoRA 自动选路；
  **Custom** 不改用户设置。选路线会写入步数/CFG/采样器/尺寸。
- **大画布策略**：目标尺寸 > 原生尺寸且检测到超分模型时，
  先按原生比例低分生成 → ESRGAN（`RealESRGAN_x4plus`）×4 → 缩放到目标；
  否则给出伪影警告。
- 模型下拉来自模型目录扫描（过滤 LoRA/VAE/TAESD/ESRGAN）；Lightning LoRA、超分模型
  自动识别，可在「模型文件夹 / LoRA / 超分模型」里手动覆盖。
- **模型目录发现**：`default_models_dir()` 从 exe 逐级向上找 `Lumina-Artist-Bin/models/`（
  `Lumina-Artist-Bin` → 仓库根），也支持 `LUMINA_MODELS_DIR`，
  并可在界面「模型文件夹」里选择。这是上一版“自动选模型/超分失效”的根因。

相关实现：`AppState::resolved_preset()/native_resolution()/use_large_canvas()/apply_route_preset()`，
`kRoutePresets[]`，`run_generate_task()`。

## 7. 训练 GUI（`examples/train/gui.cpp`）

- 侧边栏分区：**训练 / 数据集 / 配置 / 关于**。整体三列：侧边栏 / 参数栏 / 进度（loss）栏。
- 训练页：模型（下拉+浏览+模型文件夹）、Preset（Auto/SD1.5/SDXL/Custom，自动设
  分辨率/rank/alpha/lr/steps）、数据集/输出/输出名（含「预处理缓存」按钮）、参数卡片；
  右侧实时进度条、loss 曲线、停止按钮。
- 数据集页：扫描并表格列出图像/尺寸/标注，可打开数据集目录；同样有「预处理缓存」按钮。
- 配置页：导入/导出 `key = value` 训练配置；拖放目录=选数据集，拖放模型=选模型，
  拖放 `.ini`=载入配置。
- 参数卡片含高分辨率训练项 **Noise offset** 与 **Min-SNR gamma**（见第 16 节），
  默认 0（关闭），会写入/读回训练配置。
- 训练入口是 `lumina::train_lora()`；预处理入口是 `lumina::preprocess_dataset()`
  （均在 `examples/train/preprocess.{h,cpp}` + 工作线程 + 回调取消）。

---

## 8. 数据集（`D:\A-Dataset`）

已下载带标注数据集供测试：

| 路径 | 内容 |
|---|---|
| `D:\A-Dataset\pokemon` | 24 张 PNG + 同名 `.txt` 标注（来自 HF `reach-vb/pokemon-blip-captions`） |
| `D:\A-Dataset\pokemon8` | 上面前 10 张的副本，并已用 `Lumina-Artist-Train preprocess` 生成 `.latent` / `.cond` 缓存 |

模型目录 `D:\Lumina-Artist\models` 内含：SD1.5（`stable-diffusion-v1-5-Q8_0`）及大量 LoRA 适配器（写实大模型已移除）、
`stable-diffusion-xl-base-1.0-Q4_0`、Lightning LoRA（4step/8step）、`RealESRGAN_x2/x4plus`、
TAESD 等（多为 `.lumina` 容器）。

## 9. 构建

Windows + MSVC + Ninja。**必须先进入 MSVC 环境**，否则会报找不到 `assert.h`：

```bat
call "D:\VS2026\VC\Auxiliary\Build\vcvars64.bat"
set PATH=D:\VS2026\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%
cmake -S D:\Lumina-Artist -B D:\Lumina-Artist\build-lumina
cmake --build D:\Lumina-Artist\build-lumina --target sd-desktop sd-train sd-cli sd-server
```

说明：
- `examples/CMakeLists.txt` 新增静态库 `lumina_imgui`（ImGui 源）与 `lumina_gui`（共享模块），
  两个 exe 共用，避免重复编译。
- `sd-train` 在 Windows 且找到 ImGui 时定义 `LUMINA_TRAIN_GUI` 并链接 `lumina_gui`。
- `SD_BUILD_DESKTOP=ON`（默认）时构建 `sd-desktop`。
- 输出文件名与目录：二进制统一输出到仓库根的 `Lumina-Artist-Bin/`，文件名为
  `Lumina-Artist-GUI.exe` / `Lumina-Artist-Train.exe` / `Lumina-Artist-Cli.exe` / `Lumina-Artist-Server.exe`
  （CMake target 名保持不变）。

## 10. 测试方法与本轮结果

- 全程使用 `--self-test`，**不打开窗口**。
- 覆盖矩阵：`{artist,train} × {en,zh} × {light,dark} × 每个侧边栏分区` → 全部 `ok`，
  `missing_glyphs=0`、`utf8_ok=1`（第二轮复测 28 组合全部通过）。
- 额外场景：空模型目录（`upscaler=-`，走警告分支）、从 `bin` 启动（向上发现模型目录）。
- CLI 回归：`--help`、`scan`、`config-export/import`、`generate`（推理出图）正常；
  四个目标全部构建通过。
- 训练回归：`preprocess` + `train`（fp16 底模，1~5 步）成功，写出 LoRA `.safetensors`
  与 `.lumina` 副本；量化底模改为走旁路 LoRA 分支（route 2，见 11.3 第 6 条）。

---

## 11. LoRA 训练后端（第二轮已修复）

> 现状（2026-10 第二轮）：`Lumina-Artist-Train preprocess` 与 `Lumina-Artist-Train train` 均**正常**。
> 下面是第一轮的失败排查记录（保留，便于理解为何要动 ggml）以及本轮的具体修复。
> 注意：训练仍只支持 **fp16/fp32 底模**，量化（Q8/Q4）底模会返回明确错误。

### 11.1 复现命令

```sh
Lumina-Artist-Train preprocess --model Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina \
    --dataset D:\A-Dataset\pokemon8 --resolution 256 --step 64 --threads 6

Lumina-Artist-Train train --model Lumina-Artist-Bin/models/stable-diffusion-v1-5-Q8_0.gguf.lumina \
    --dataset D:\A-Dataset\pokemon8 --output D:\A-Dataset\out \
    --precision fp16 --rank 4 --alpha 4 --lr 1e-4 --steps 1 --resolution 256 \
    --threads 6 --save-every 1 --log-every 1 --no-compress \
    --target-modules to_q,to_k,to_v,to_out.0
```

### 11.2 逐步现象与根因

1. **`GGML_ASSERT(!node->view_src || ...)` @ `ggml/src/ggml.c:7648`**
   `ggml_build_backward_expand` 不支持 inplace 算子；SD UNet 前向大量使用
   `ggml_add_inplace` / `ggml_mul_inplace` / `ggml_silu_inplace`（见
   `src/model/common/ggml_block.hpp`、`src/core/ggml_extend.cpp`）。
   → 需要一个「训练时禁用 inplace」的开关。
2. 禁用 inplace 后：**`unsupported unary op for backward pass: GELU`**
   SD 的 `FeedForward` 用 `GEGLU`（`src/model/common/block.hpp`），
   ggml 只对 ABS/SGN/NEG/STEP/RELU/SILU/EXP/EXPM1/SOFTPLUS 有反向。
   → 可让训练改用 `GELU_QUICK` 并补其反向。
3. 补 `GELU_QUICK` 反向（`y=x·sigmoid(1.702x)`，导数 `s + z·s·(1-s)`，用
   `ggml_sigmoid` 拼出，无需常量）后：**`GGML_ASSERT(ggml_is_contiguous(grad))` @ CONT 反向**。
4. 让 CONT 反向对非连续 grad 先 `ggml_cont` 后：**`binary-ops.cpp:59 GGML_ASSERT(nb00 == sizeof(src0_t))`**
   即在**计算阶段**遇到非连续梯度参与二元运算。说明梯度累积/传播路径里仍会产生非连续张量，
   需要成体系地处理（例如在 `ggml_add_or_set`/相关反向里 cont）。

### 11.3 第二轮已完成的修复

1. **inplace 开关（ggml）**：新增 `ggml_set_inplace_enabled(bool)`。
   把 `ggml.c` 中全部 31 处 `inplace ? ggml_view_tensor(...) : ggml_dup_tensor(...)`
   改为 `(inplace && g_ggml_inplace_enabled) ? ...`。`train_lora` 进入时关闭、
   结束时恢复，因此前向图不再含 autograd 无法处理的 view。
2. **`GELU_QUICK` 反向（ggml）**：在 `GGML_OP_UNARY` 反向 switch 中新增
   `GGML_UNARY_OP_GELU_QUICK`：`y' = s + z·s·(1-s)`，`z = 1.702x`，
   `s = sigmoid(z)`，`1-s = sigmoid(-z)`，全部用现成算子拼出。
   同时给 `GGMLRunnerContext` 加 `bool training`，`GEGLU`/`GELU`/`Mlp` 在训练时
   改用 `ggml_ext_gelu_quick`（精确 GELU 没有可用反向原语）。
3. **`CONT` 反向容忍非连续 grad（ggml）**：不再断言 `ggml_is_contiguous(grad)`，
   而是先 `ggml_cont` 再 reshape。
4. **梯度累积归一化（ggml）**：`ggml_add_or_set` / `ggml_sub_or_set` 在相加前把
   非连续梯度 cont，避免 CPU 二元算子 `nb00 == sizeof(src0_t)` 断言。
5. **共享预处理**：把预处理器从 `examples/train/main.cpp` 抽到
   `examples/train/preprocess.{h,cpp}`，同时供 CLI 和 GUI（Dataset / Train 页的
   「预处理缓存」按钮）使用。
6. **量化底模旁路 LoRA（route 2）**：`TrainableLoraAdapter::forward_with_lora` 对量化的
   目标权重不再调用 `patch_weight`（也就不会 `ggml_ext_cast_f32` 反量化），而是把量化权重
   留在推理的 `ggml_mul_mat` 快路径上，额外加一条 F32 的 LoRA 分支：
   `y = W_q·x + (alpha/rank)·B·(A·x)`，最后 `ggml_add` 相加。量化 `W_q` 只作为冻结的
   `src0`，其反向走 `ggml_out_prod`（已支持量化 src0），梯度只经 F32 分支与激活传播。
   （早期版本是先 `ggml_ext_cast_f32` 再相加，块量化下会崩，已移除该保护性拒绝。）

### 11.4 对 GUI 的影响

- `Lumina-Artist-Train` 训练页按钮现已可用；后端修复后点击开始训练会真正跑完并保存 checkpoint。
- Dataset / Train 页新增「预处理缓存」按钮（共享 `preprocess_dataset`）。
- 训练与预处理都在工作线程，支持停止；状态栏显示进度条。

---

## 12. 本轮改动文件清单

新增：
```
examples/common/gui/lumina_i18n.h/.cpp
examples/common/gui/lumina_theme.h/.cpp
examples/common/gui/lumina_gui.h/.cpp
examples/train/gui.h/.cpp
examples/train/preprocess.h/.cpp          # 第二轮：共享预处理器
wikis/training_dataset_gui.md               # 第二轮：数据集与参数指南
```

修改：
```
examples/desktop/main.cpp            # 三列布局：侧边栏 + 参数栏 + 出图栏
examples/train/gui.cpp               # 三列布局 + 预处理按钮 + 进度显示
examples/train/main.cpp              # preprocess 改用共享 preprocess_dataset
examples/train/CMakeLists.txt        # 加入 preprocess.cpp
examples/common/gui/lumina_gui.h/.cpp# 侧边栏控件 nav_item / NavIcon / sidebar_width
examples/common/gui/lumina_i18n.h/.cpp# 新增预处理器相关文案
examples/desktop/CMakeLists.txt      # 输出名 Lumina-Artist
examples/train/CMakeLists.txt        # 输出名 Lumina-Artist-Train
examples/cli/CMakeLists.txt          # 输出名 Lumina-Artist-Cli
examples/server/CMakeLists.txt       # 输出名 Lumina-Artist-Server
examples/CMakeLists.txt              # lumina_imgui / lumina_gui
src/core/ggml_runner.h               # GGMLRunnerContext::training
src/model/common/block.hpp           # 训练时 GEGLU/GELU/Mlp 用 GELU_QUICK
src/training/training.h              # 默认数据集 D:\A-Dataset
src/training/training.cpp            # inplace 关闭、量化底模旁路 LoRA(route 2)、参数校验
src/training/training.cpp
README.md / wikis/desktop.md / wikis/training.md / 使用指南.md
```

第二轮修改（训练修复相关）：
```
ggml/include/ggml.h                  # ggml_set_inplace_enabled 声明
ggml/src/ggml.c                      # inplace 开关、GELU_QUICK 反向、CONT/梯度连续性
```

---

## 13. 回退与排错速查

- 想恢复旧构建：删除 `build-lumina/` 重新按第 9 节配置即可。
- 对话框标题又乱码：确认走的是 `GetOpenFileNameW` 等宽字符 API，且 `--self-test` 的
  `utf8_ok=1`。
- 界面又发糊：确认进程 DPI 感知已启用、字体为整数像素。
- 找不到模型/超分/LoRA：检查「模型文件夹」，或设 `LUMINA_MODELS_DIR`；
  自测的 `[route]` 行会打印实际发现结果。
- 中文缺字：自测 `missing_glyphs` 必须为 0；为 0 说明字形范围覆盖完整。

---

## 14. 第四轮：交互修复与适配器（2026-10-15）

本轮在原有三列布局上做的交互与功能修复，配合根目录 `HANDOVER.md` 第 15 节。

### 14.1 动画与闪屏

页面切换的淡入太快会像闪一下，本轮放慢并对齐帧率无关的平滑速度：

| 位置 | 旧速度 | 新速度 |
|---|---|---|
| 分区内容淡入 `content_fade`（两个程序） | `damp(...,14)` | `damp(...,7)` |
| 生成图预览淡入 `preview_fade`（Artist） | `damp(...,9)` | `damp(...,7)` |
| 侧边栏宽度动画 `animate_value`（两个程序） | `13.0`（原 18） | `13.0` |
| 导航项选中/悬停过渡 | `damp(...,20/24)` | `damp(...,13/16)` |

### 14.2 模型下拉自动刷新

- 新增 `AppState::maybe_refresh_models(popup_open)` 与
  `TrainState::maybe_refresh_models(popup_open)`：用 `ImGui::GetTime()` 节流 1.5s
  重扫模型目录，`ImGui::IsItemActive()` 判断下拉是否展开，展开时暂停以免列表跳动。
- 移除了模型下拉右侧的「刷新」按钮，下拉占满整行；「模型系列」行显示「自动刷新」。

### 14.3 控件横向对齐

- `draw_sampling_card`（步数/CFG、种子/随机）与 `draw_size_card`（宽/高）改为
  两列 `BeginTable(..., ImGuiTableFlags_SizingStretchSame)`，每格
  `SetNextItemWidth(-1.0f)`。之前用 `BeginGroup/SameLine/BeginGroup`：`SameLine`
  会把上一组的行高带进 `CurrLineSize`，导致右列整体比左列低约 6px（截图实测）。
- 采样器与张数改为整行宽度。

### 14.4 单箭头折叠按钮

`lumina::gui::collapse_button` 由双 chevron 改为单个 chevron（`‹` / `›`）。

### 14.5 适配器（LoRA）卡片

`Lumina-Artist` 生成页新增「适配器（LoRA）」卡片：

- 顶部下拉列出模型目录里发现的 LoRA（`list_lora_files`，名字含 `lora`/`lycoris`），
  选中即追加一个适配器槽；「添加适配器」按钮可加空槽再手动浏览。
- 每个槽：启用勾选、`path_field`（输入框+浏览）、权重滑块（0–2）。
- `run_generate_task` 把启用的槽 + 自动识别的 Lightning LoRA 一起构造为
  `std::vector<sd_lora_t>` 传给 `generate_image`。
- 「Lightning LoRA」单独一个折叠区，仍可覆盖自动识别的 Lightning 文件。

### 14.6 训练导出的 GUI

`Lumina-Artist-Train` 训练参数卡片新增「训练后导出」：单独导出适配器、合并进基座、
合并模型文件名；`TrainingConfig` 增加对应字段，状态栏同时显示合并模型文件名。

### 14.7 自测

16 个组合（{Artist,Train} × {0..3 tab} × {zh,en}）全部
`missing_glyphs=0 utf8_ok=1 -> ok`；命令见 `HANDOVER.md` 15.4。

---

## 15. 第五轮：图生图、适配器命名/提示词模板、动画修复（2026-10-15）

> 服务端 / CLI / 模型侧的对应改动见根目录 `HANDOVER.md` 第 15、16 节。

### 15.1 图生图（img2img）卡片

`Lumina-Artist` 生成页在提示词卡片之后新增「图生图（img2img）」卡片：

- **初始图像** `init_image_path`（文件对话框，png/jpg/jpeg/webp/bmp）
- **重绘强度** `strength`（0–1 滑块，默认 0.75）
- **蒙版** `mask_image_path`（可选，白色=重绘）
- 「清除」按钮清空两个路径
- 未填初始图时完全等同文生图（`have_init=false`）

`run_generate_task`：在计算出的生成尺寸上用 `load_sd_image_from_file()` 加载
init/mask（init 用原生通道、mask 用单通道），赋给 `sd_img_gen_params_t` 的
`init_image` / `mask_image` / `strength`，生成结束后 `free`。仍支持大画布
ESRGAN 路线与适配器叠加。

### 15.2 适配器命名与显示

- 23 个适配器文件按用途重命名：`realism-photo-lora`、`realistic-vision-lora`、
  `anime-ghibli-lora`、`anime-ghibli-iv-lora`、`anime-shinkai-lora`、
  `style-{pixel-art,coloring-book,3d-render,storybook,cute-cartoon,watercolor,sketch,monet-oil,cubism,illustration,retro-cgi,cyberpunk,illusion}-lora`、
  `accel-{lcm-sd15,hyper-4step,hyper-8step,lightning-sdxl-4step,lightning-sdxl-8step}-lora`。
- 桌面 GUI 新增 `adapter_display_name()`，去掉 `.lumina`/`.safetensors` 等后缀，
  下拉框与适配器槽显示 `anime-ghibli-lora` 这种简称。
- 服务器 `refresh_lora_cache` 同样去掉 `.safetensors`，WebUI 列表显示干净名称。

### 15.3 提示词模板自动填写

- `Lumina-Artist-Bin/models/adapters.txt`（制表符分隔 `名称 触发词 步数 CFG 采样器 说明`）。
- 桌面 GUI 新增 `AdapterMeta` + `load_adapter_meta()`（`refresh_assets()` 时读取）；
  添加/选择/首次填写适配器路径时 `apply_adapter_template()`：
  - 触发词前置到正向提示词（已存在则不重复）；
  - 少步适配器自动设置 `steps`/`cfg`/`sampler`。
  - 每个适配器槽显示说明、悬停显示触发词，并有「应用模板」按钮重新套用。
- WebUI：capabilities 的 `loras[]` 带上 `trigger/note/steps/cfg/sampler`；
  `renderLoras()` 显示 `名称 · 说明`，勾选时 `applyAdapterTemplate()` 自动填写。
- 文案：`lumina_i18n` 新增 `apply_template`。

### 15.4 页面切换动画修复

- 现象：第一次切换正常，之后每次切换闪一下。
- 根因：`section` 是在同一帧稍后的 `draw_sidebar()` 里被点击改掉的，而
  `draw_root` 在帧首才比较 `section`/`last_section` 并重置 `content_fade=0`。
  于是切换那一帧先以 `alpha=1.0` 完整画一遍新页面，下一帧才归 0。
- 修复：把「检测变化 + `content_fade=0`」移到 `draw_sidebar()` 之后、绘制 body
  之前（`draw_root` 与训练 GUI 的 `draw_root` 都改了）。

### 15.5 自测

`{Lumina-Artist,Lumina-Artist-Train} × {tab 0..3} × {zh,en}` 共 16 组
`missing_glyphs=0 utf8_ok=1 -> ok`；WebUI JS 经 `node --check` 通过；
服务器 `GET /sdcpp/v1/capabilities` 返回 23 个适配器（16 个带触发词、5 个带少步参数）。

---

## 16. 第六轮：训练 GUI 的高分辨率参数（2026-10-16）

> 训练后端的对应改动见根目录 `HANDOVER.md` 第 17 节。

- `examples/train/gui.cpp` 训练参数卡片新增两个输入框：**Noise offset**
  （高分辨率训练，建议 0.1）与 **Min-SNR gamma**（建议 5）；均为 `0` 即关闭。
- `TrainingState` 新增 `offset_noise` / `min_snr_gamma`，`to_config()` /
  `apply_config()` 与 `TrainingConfig` 双向同步，因此配置导入/导出、预设、
  拖放 `.ini` 都会带上这两个值。
- 无新文案键：标签用中英通用短名（仅训练 GUI 使用）。
- 自测：`Lumina-Artist-Train --self-test` 仍 `frames=3 missing_glyphs=0 utf8_ok=1 ok`。

---

## 17. 第七轮：`enable_bucketing` 生效 + 画幅比例预设（2026-10-16）

> 训练后端/预处理改动见根目录 `HANDOVER.md` 第 18 节。

- **训练 GUI**：数据集页/训练页「宽高比分桶」勾选框现在真正生效（接进
  `preprocess.cpp`）：勾选=按 11 种比例分桶，取消=全部统一成 `分辨率×分辨率`
  正方形。语义见 `wikis/training.md`。
- **生成 GUI（`Lumina-Artist`）**：`draw_size_card` 在固定像素预设下新增一行
  11 个画幅比例按钮（`1:1 … 4:5`）；点击保持当前像素面积、按比例重排并对齐 64
  （`apply_aspect_ratio()`，如 512² → 16:9 = 704×384）。
- **WebUI**：输出尺寸行同样新增 11 个 `data-aspect` 按钮，内联 JS 做同样的
  面积保持换算；`node --check` 通过。
- 自测：`Lumina-Artist-GUI --self-test` / `Lumina-Artist-Train --self-test` 均
  `missing_glyphs=0 utf8_ok=1 ok`。

---

## 18. 第八轮：窗口/导航栏命名、无横杠、生成闪退修复（2026-11-03）

> 产物命名、Build 12、CLI/Server 启动 Logo、GGML Q4 速度验证见根目录
> `HANDOVER.md` 第 19 节。

### 18.1 窗口标题与导航栏

可执行文件名仍使用连字符，但**界面内显示标题不再带横杠**：

| 位置 | 生成程序 | 训练程序 |
|---|---|---|
| 窗口标题 | `Lumina Artist GUI` | `Lumina Artist Train` |
| 侧边栏品牌行 | `Lumina Artist GUI` | `Lumina Artist Train` |
| 关于页标题 | `Lumina Artist GUI` | `Lumina Artist Train` |
| ImGui 根窗口 ID | `Lumina Artist GUI##root` | `Lumina Artist Train##root` |
| 控制台帮助标题 | `Lumina Artist GUI Build 12` | `Lumina Artist Train` |

构建产物仍为 `Lumina-Artist-GUI.exe` / `Lumina-Artist-Train.exe` /
`Lumina-Artist-Cli.exe` / `Lumina-Artist-Server.exe`。

### 18.2 生成闪退（GUI 侧）

现象：点击「生成图像」后约 30~60 秒闪退；WER 为 `BEX64` / `ucrtbase.dll` /
`0xc0000409`，属于 abort / 未处理异常。

根因：模型目录里自动检测到的是 **SDXL Lightning LoRA**，但自动填充逻辑把它填给了
SD1.5 模型；运行时 LoRA 的卷积路径通道不匹配，最终在 ggml `ggml_im2col` 的
`GGML_ASSERT(a->ne[2] == b->ne[2])` 处 abort。

GUI 修复：

- `AppState` 新增 `lora_path_auto`：只有自动填的 Lightning 路径会被自动更新/清理；
  用户手动输入或浏览选择的路径不会被覆盖。
- `refresh_auto_lightning()`：
  - 只有 `family == "sdxl"` 才自动检测并填充 Lightning；
  - SD1.5 不再自动套用 SDXL Lightning；
  - 切换模型时，旧路径若是自动填充会被清空；手动路径保持原样。
- `run_generate_task` 增加 `auto_lightning_allowed` 保护；自动 Lightning 与模型家族不符时不传入。
- 生成期间 `maybe_refresh_models(..., busy)` 直接返回；拖放文件在 `busy` 时也忽略，
  避免 UI 线程和工作线程并发修改模型/LoRA 路径。
- 生成工作线程拆成 `run_generate_task_impl()` + 异常兜底 `run_generate_task()`：
  - `std::exception` / 未知异常不再触发 `std::terminate`，而是写入状态栏并结束任务；
  - `ActiveContextGuard` 先清空取消句柄，再释放 `sd_ctx_t`；
  - `SdImageGuard` / `SdImageArrayGuard` 保证异常路径释放 init/mask/生成图缓冲；
  - `start_task` 捕获线程创建失败。

后端侧修复见 `HANDOVER.md` 19.4：`lora.hpp` 的 conv2d LoRA 通道兼容性检查，
不兼容张量跳过而不是让 ggml 断言。

### 18.3 自测

```text
Lumina-Artist-GUI --self-test（SD1.5）
  [route] family=sd15 ... lightning=-
  [ui-self-test] frames=3 missing_glyphs=0 utf8_ok=1 -> ok

LUMINA_MODEL=Lumina-Artist-Bin/models/stable-diffusion-xl-base-1.0-Q4_0.gguf.lumina \
  Lumina-Artist-GUI --self-test
  [route] family=sdxl ... lightning=accel-lightning-sdxl-4step-lora.safetensors.lumina
  [ui-self-test] ... -> ok

Lumina-Artist-Train --self-test
  [ui-self-test] ... -> ok
```

全程使用 `--self-test` / `--help`，没有打开窗口；测试结束后已清理临时文件，
没有操作无关进程。

### 18.4 本轮改动文件

```text
examples/desktop/main.cpp     窗口/导航/关于/根窗口标题；Lightning 家族判断；
                              lora_path_auto；生成线程异常兜底与 RAII；busy 时暂停刷新
examples/train/gui.cpp        窗口/导航/关于/根窗口标题
examples/train/main.cpp       控制台帮助标题
src/model/adapter/lora.hpp    conv2d LoRA 通道兼容性检查
HANDOVER_GUI.md               本节
```

---

## 19. 第九轮：模型目录迁移与适配器说明（2026-11-04）

> 后端 models 迁移、Server 35020、assets/压缩复核见 `HANDOVER.md` 第 20 节。

### 19.1 GUI 模型目录

- `models/` 已移动到 `Lumina-Artist-Bin/models/`。
- GUI 与 Train GUI 启动时调用 `use_executable_directory()` 切换到 exe 所在目录；
  `default_models_dir()` 直接返回相对 `models`，因此默认路径为 `./models`。
- `LUMINA_MODELS_DIR` 仍可覆盖；不存在的目录不会回退到旧的仓库根 `models/`。
- 从仓库根执行 `Lumina-Artist-Bin/Lumina-Artist-GUI.exe --self-test` 已验证仍能找到
  `Lumina-Artist-Bin/models`（自测会切到 exe 目录）。

### 19.2 适配器用途说明

- `Lumina-Artist-Bin/models/adapters.txt` 的 23 个适配器全部补齐中英双语 `note`。
- GUI「适配器（LoRA）」添加下拉现在显示：

  ```text
  名称 · 用途说明
  ```

  例如 `style-watercolor-lora · 水彩 / Watercolor`、`accel-lcm-sd15-lora · LCM 加速 4步 / LCM fast 4-step`。
- 已添加的适配器槽继续显示说明、触发词提示、权重/启用和「应用模板」。
- WebUI 的高级设置与「合并适配器」列表也同步显示用途说明；
  未在 `adapters.txt` 中登记的文件显示 `未标注用途 / No description`。
- Server 的 LoRA 扫描现在只接受 `lora` / `lycoris` / `adapter` 命名的文件，
  默认 `./models` 不会再让底模出现在适配器列表里。

### 19.3 自测

```text
Lumina-Artist-GUI --self-test  -> [route] family=sd15 ... upscaler=RealESRGAN_x4plus... ok
Lumina-Artist-Train --self-test -> ok
Server capabilities（从 bin 启动，35020）-> models=2, loras=23, note=中英双语
```

### 19.4 本轮改动文件

```
examples/desktop/main.cpp    相对 ./models；启动切到 exe 目录；适配器下拉显示用途
examples/train/gui.cpp       相对 ./models；启动切到 exe 目录
examples/server/webui_index.h 适配器/合并列表显示中英用途
Lumina-Artist-Bin/models/adapters.txt  23 个适配器中英用途说明
HANDOVER_GUI.md              本节
```

---

## 20. 第十轮：GUI / WebUI 生成进度（2026-11-04）

> Server 侧的 `progress` JSON 字段见 `HANDOVER.md` 第 21 节。

### 20.1 GUI 进度条

- 生成工作线程安装 `sd_set_progress_callback`，回调把模型加载/采样进度写入
  `AppState::progress`；任务结束由 RAII guard 清除。
- `draw_generate_tab` 在 Generate/Stop 按钮下方新增进度条和百分比。
- `draw_status_bar` 原有的进度条现在显示真实进度（不再恒为 0）。
- 回调只更新带互斥锁的状态字段，不在工作线程碰 ImGui。

### 20.2 WebUI 进度

- 请求体默认加 `preview: "proj", preview_interval: 1`。
- `pollJob()` 使用 `job.progress` 显示：
  - `生成中… 12/24 步 · 已用 30s`
  - 进度条 5%–95%，完成后 100%
- 新增 `#livePreview` 图片，在生成中显示后端返回的最新预览帧；
  任务完成/失败时隐藏。
- 排队、生成、完成、失败/取消状态都有对应文案。

### 20.3 自测

```text
Lumina-Artist-GUI --self-test -> ok
Lumina-Artist-Server 启动/35020 -> ok
Server capabilities -> models=2, loras=23
```

本轮未做完整长生成测试，避免在 8 GB 内存机器上加载大模型；改动已通过编译和无窗口自测。

---

## 21. 第十一轮：路线切换联动基座模型（2026-11-04）

> 后端/WebUI 的路线逻辑见 `HANDOVER.md` 第 22 节。

### 21.1 GUI 路线行为

- 选择 **SD1.5** 路线：自动把基座模型切到 `./models` 中第一个非 XL 模型。
- 选择 **SDXL** 或 **SDXL + Lightning** 路线：自动切到第一个 XL 模型。
- 没有匹配模型时，对应路线按钮禁用；Lightning 路线还要求检测到 Lightning LoRA。
- SDXL base 路线会自动关闭 Lightning；Lightning 路线会自动开启。
- Auto 路线不主动换模型，只根据当前模型选择预设。
- 手动选择与显式路线家族不匹配的模型时，自动回退到 Auto 并重新应用预设。
- `AppState` 新增 `model_path_is_sdxl()`、`has_family_model()`、
  `select_model_for_family()`；切换模型后同步 `model_index`、`family` 和自动 LoRA。

### 21.2 生成线程保护

`run_generate_task_impl()` 的自动 Lightning 应用增加路线判断：
只有 Auto / Lightning / Custom 路线允许自动套用；SDXL base 路线不会偷偷应用
Lightning LoRA，即使 `./models` 中存在该文件。

### 21.3 自测

```text
Lumina-Artist-GUI --self-test（SD1.5） -> lightning=-, ok
Lumina-Artist-GUI --self-test（SDXL）  -> lightning=accel-lightning-sdxl-4step..., ok
```

本轮未做完整长生成；改动已通过编译和无窗口自测。
