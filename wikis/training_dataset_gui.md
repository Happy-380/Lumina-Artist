# 用 Lumina-Artist 训练「风格 + 角色」LoRA：数据集制作与参数设置

> 适用版本：`Lumina-Artist-Train.exe` / `Lumina-Artist-GUI.exe`（2026-10 三列 GUI 版本）。
> 目标读者：想用手头的扩散模型，训练一个**特定画风**和**几个不同角色**，
> 并主要通过桌面 GUI 操作的用户。
>
> 相关文档：训练后端细节见 `wikis/training.md`，界面说明见 `wikis/desktop.md`。

---

## 0. 先看结论（重要）

1. **一个 LoRA 只学一个概念。** 想要「1 个画风 + 3 个角色」，正确做法是训练
   **4 个 LoRA**（1 个风格 LoRA + 3 个角色 LoRA），生成时用
   `<lora:style:0.8>` 叠加 `<lora:charA:0.7>`。不要指望一个 LoRA 同时学会
   风格和多个独立角色。
2. **训练前必须先「预处理」（Preprocess）**，为每张图生成 `.latent` 与 `.cond`
   缓存。GUI 的 **Dataset / Train** 页都有「预处理缓存」按钮。换了底模或分辨率，
   要重新预处理。
3. **数据集可以分辨率/比例不一致。** 默认开启的「宽高比分桶」会按每张图最接近的
   比例（1:1、4:3、3:4、3:2、2:3、16:9、9:16、2:1、1:2、5:4、4:5）各建一个 bucket，
   面积≈分辨率²；不想分桶就取消该勾选，全部统一成正方形。详见 `wikis/training.md`。
4. **量化底模（Q8_0 / Q4_0 的 `.gguf`）现在可以训练。** 对量化的目标层，训练器
   保留量化权重走推理的 `ggml_mul_mat` 快路径，把 LoRA 作为旁路分支叠加
   （`y = W_q·x + (α/r)·B·(A·x)`），不再把 `W_q` 反量化成 F32。fp16/fp32 底模同样支持
   （本仓库现存的 SD1.5 底模是量化版 `stable-diffusion-v1-5-Q8_0.gguf.lumina`）。
5. **CPU 训练很慢。** 本机实测 256×256、6 线程约 40 秒/步。请先用
   256 分辨率 + 1~5 步跑通流程，再放大。SD1.5 用 512、SDXL 用 1024。
6. **GUI 参数只管训练，VAE/文本编码器在预处理阶段用一次，训练时冻结。**

---

## 1. 概念与命名：先决定「学什么」

| 类型 | 学什么 | 触发词 | 典型数据量 |
|---|---|---|---|
| **风格 LoRA** | 画风、笔触、上色、质感 | 一个风格词，如 `mystic ink style` | 30–100 张 |
| **角色 LoRA** | 某个角色的面容/发型/服装 | 一个唯一角色词，如 `sks girl`、`lin char` | 15–40 张 |
| 物体/道具 LoRA | 某个具体物件 | 一个唯一词 | 15–30 张 |

> 触发词（trigger word）建议使用底模不认识的生僻组合（如 `zq style`、
> `sks girl`），避免和现有词汇冲突。多个概念**必须**用不同触发词。

---

## 2. 数据集目录结构

`--dataset` / 「数据集文件夹」指向一个目录，程序会**递归**扫描其中的图片。
支持 `.png / .jpg / .jpeg / .webp / .bmp`。

每张图片的标注（caption）来源二选一：

* **同名 `.txt`**（默认，后缀可在 GUI 改）：`a.png` ↔ `a.txt`
* **同名 `.json`**，含 `caption` / `prompt` / `text` 字段之一

推荐结构（风格和角色分开，各自独立训练）：

```
D:\LuminaTrain\
├── style_ink\                 # 风格 LoRA 数据集
│   ├── 001.png
│   ├── 001.txt
│   ├── 002.png
│   └── 002.txt
├── char_lin\                  # 角色 A 数据集
│   ├── front.png  front.txt
│   ├── side.png   side.txt
│   └── ...
└── char_mia\                  # 角色 B 数据集
    ├── ...
    └── ...
```

预处理后，每个 `xxx.png` 旁会多出 `xxx.latent`（VAE 潜变量）和 `xxx.cond`
（文本条件）。这两个文件可以随时删除重建。

> 也可以在同一个目录里混放多个角色，用不同触发词区分，但效果通常不如分开训
> 再组合。初学者强烈建议「一个概念一个目录」。

---

## 3. Caption 标注怎么写

标注决定 LoRA「学到什么」。核心原则：**把你想让它学的东西留给触发词，把不
希望它绑定的东西写清楚。**

### 3.1 风格 LoRA

* 触发词放最前，后面描述**画面内容**（人物、场景、物体），**不要**描述风格本身。
* 如果每张图都写 `anime style`，模型会把风格和这些词绑死，反而学不纯。

```
mystic ink style, a young woman standing in a bamboo forest, full body
mystic ink style, a castle on a hill at sunset
mystic ink style, close-up portrait of an old man with a beard
```

### 3.2 角色 LoRA

* 触发词放最前；描述**姿势、背景、光照、服装变化**，但**不要**反复描述角色固有的
  面部特征（否则模型会把这些特征和那些词绑定）。
* 尽量覆盖多角度、多表情、多服装，帮助模型分离「角色本身」和「场景」。

```
sks girl, smiling, wearing a red hoodie, indoor cafe background
sks girl, side profile, rainy street at night
sks girl, full body, sitting on a bench, autumn park
```

### 3.3 标注小贴士

* 长度 10–40 个词/标签即可，自然语言或逗号标签都行。
* 每张图都要包含触发词（角色尤其重要；风格可以每张都写）。
* 不要复制同一句话给所有图；描述差异能减少过拟合。
* 不要在标注里写画质词（`8k, masterpiece, best quality`），训练不需要。

---

## 4. 图片的选择与数量

| 项目 | 建议 |
|---|---|
| 数量 | 角色 15–40 张；风格 30–100 张 |
| 分辨率 | SD1.5 ≥ 512；SDXL ≥ 1024（原图越大越好）；这是目标**面积**，不是固定边长 |
| 画幅比例 | 可混合（默认分桶）；开桶后按上面 11 种比例各自的 bucket 处理 |
| 内容 | 角色：多角度/表情/服装；风格：多题材、构图多样 |
| 避免 | 重复图、水印/文字、明显 AI 伪影、把要学的特征写进标注 |
| 构图 | 角色尽量包含半身和全身，避免只拍大脸导致只会画头像 |

裁剪：保持原始宽高比即可，程序会做**宽高比分桶**（bucketing）缩放。
不要强行裁成正方形。

---

## 5. 预处理（训练前必须做一次）

预处理用冻结的 VAE + 文本编码器把每张图编码成 latent、把标注编码成文本条件。

### 5.1 GUI 操作

1. 打开 `Lumina-Artist-Train.exe`（无参数）。
2. 左侧导航进入 **Dataset**（数据集）页，或 **Train**（训练）页。
3. 选择 **数据集文件夹**（和底模）。
4. 点击 **预处理缓存 / Preprocess cache**，状态栏会显示进度。
5. 完成后目录里出现 `.latent` / `.cond`。

### 5.2 CLI 等价命令

```sh
Lumina-Artist-Train preprocess \
    --model Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina \
    --dataset D:\LuminaTrain\char_lin \
    --resolution 512 --step 64 --threads 6
```

* `--resolution`：训练分辨率（SD1.5 常用 512；先用 256 试跑）。
* `--step`：分桶对齐步长，保持 64。
* 预处理和训练**必须使用同一个底模**，否则会报
  `cached text conditioning has an unexpected hidden size`。
* 改了分辨率要重新预处理（latent 尺寸会变）。

---

## 6. GUI 参数逐项说明（重点）

打开 **Train**（训练）页，从上到下四张卡片：

### 6.1 模型（Diffusion model）

| 字段 | 说明 | 建议 |
|---|---|---|
| 模型路径 / 下拉 | 底模（UNet）。支持 `.safetensors` / `.lumina` / `.gguf`（含 Q8/Q4 量化） | fp16/fp32 或量化 `.gguf` 均可 |
| 模型文件夹 | 自动发现的目录，可改 | 保持默认 |
| 外部 VAE（可选） | 一般留空 | 留空 |

### 6.2 预设（Preset）

| 选项 | 作用 |
|---|---|
| Auto | 按模型名（含 `xl`/`sdxl`）自动选 SD1.5 或 SDXL |
| SD1.5 | 512、rank 16、alpha 16、lr 1e-4、2000 步 |
| SDXL | 1024、rank 32、alpha 32、lr 1e-4、2000 步 |
| Custom | 完全手动，不改你的值 |

选预设只是**填入推荐值**，之后仍可手动微调。

### 6.3 数据（Dataset / Output）

| 字段 | 说明 |
|---|---|
| 数据集文件夹 | 图片所在目录（递归） |
| **预处理缓存** | 生成 `.latent` / `.cond`，**训练前必点** |
| 输出文件夹 | checkpoint 保存位置 |
| 输出名称 | LoRA 文件名前缀（默认 `lumina_lora`） |

### 6.4 训练参数（Training parameters）

| 字段 | 作用 | 风格 LoRA | 角色 LoRA |
|---|---|---|---|
| **精度 Precision** | 见下方说明 | `fp16` | `fp16` |
| **LoRA 秩 rank** | 容量。越大越能记细节，也越易过拟合 | 8–16 | 8–32 |
| **LoRA alpha** | 缩放强度，通常 = rank | = rank | = rank |
| **学习率 lr** | 学习速度 | 5e-5 – 1e-4 | 1e-4 – 3e-4 |
| **最大步数** | 训练总步数 | 1000–2500 | 800–2000 |
| **批大小 batch** | 每次喂几张 | 1（CPU） | 1（CPU） |
| **梯度累积 accum** | 累积多少步再更新，等效放大 batch | 1–4 | 1–4 |
| **分辨率 resolution** | 必须与预处理一致 | 512（试跑 256） | 512（试跑 256） |
| **随机种子 seed** | 复现用 | 42 | 42 |
| **保存间隔 save every** | 每 N 步存一个 checkpoint | 250–500 | 250–500 |
| **日志间隔 log every** | 每 N 步刷新 loss | 10 | 10 |
| **权重衰减 weight decay** | 正则化，防过拟合 | 0.01 | 0.01 |
| **噪声偏移 Noise offset** | 高分辨率训练：给训练噪声加逐通道恒定偏移，修复 SD1.5 高分下的低频/构图崩坏。`0` 关闭 | 高分训练设 `0.1` | 高分训练设 `0.1` |
| **最小 SNR gamma Min-SNR gamma** | 高分辨率训练：按 `min(SNR,γ)/SNR` 给各时间步损失加权，稳定微调。`0` 关闭 | 高分训练设 `5` | 高分训练设 `5` |
| **Lumina level** | checkpoint 的 `.lumina` 压缩级别（**1–9**，越大越慢；6 为默认） | 6 | 6 |
| **压缩检查点** | 是否额外输出 `.lumina` | 勾选 | 勾选 |
| **宽高比分桶 bucketing** | 开：每张图按最近的 11 种比例（1:1/4:3/3:4/3:2/2:3/16:9/9:16/2:1/1:2/5:4/4:5）分桶，保留构图；关：所有图统一裁剪缩放到 `分辨率×分辨率` 正方形 | 勾选 | 勾选 |
| **标注后缀 caption extension** | 标注文件后缀 | `.txt` | `.txt` |
| **目标模块 target modules** | 训练哪些层 | 默认即可；轻量可只留 `to_q,to_k,to_v,to_out.0` | 同左 |

**训练后导出（Export after training）** 参数组：

| 字段 | 作用 | 默认 |
|---|---|---|
| **单独导出 LoRA 适配器** | 保留训练得到的 `lumina_lora.safetensors`（及 `.lumina` 副本） | 勾选 |
| **将适配器合并进基座模型** | 训练结束后把 LoRA 烘焙进底模，另存一个独立模型 | 不勾选 |
| **合并模型文件名** | 合并模型的输出文件名；无扩展名时按底模补 `.gguf`（量化底模）或 `.safetensors` | `lumina_merged` |

若只想要合并模型，可取消「单独导出适配器」并勾选「合并」：合并成功后训练产出的
适配器会被自动删除（合并失败则保留，避免白跑）。命令行等价参数为
`--no-export-adapter --merge --merged-name <name>`；也可在训练后用
`Lumina-Artist-Train merge --model <底模> --adapter <LoRA>... --output <out>` 单独合并。

> **关于高分辨率（Noise offset / Min-SNR gamma）**：这两个是训练层面的高分修复，
> 只在你想让 SD1.5 在 768/1024 下也稳时开启（都填 `0` 即保持原行为）。用法：把
> `分辨率` 与**预处理**都改成目标分辨率（如 768），Noise offset 填 `0.1`、
> Min-SNR gamma 填 `5`，再配合生成端的 hires-fix 使用。原理与完整命令行见
> `wikis/training.md` 的「High-resolution fine-tuning (SD1.x)」。

> **关于「精度 Precision」**：当前版本的训练后端会直接使用底模文件本身的权重类型，
> `precision` 下拉**不会**把底模转成 int8/int4（该选项目前不影响加载的权重类型）。
> 训练时选 `fp16` 即可。量化底模（Q8_0/Q4_0 `.gguf`）可直接训练：量化目标层保留在
> 推理的 `ggml_mul_mat` 快路径上，LoRA 作为旁路分支叠加，不会反量化成 F32。

### 6.5 步数怎么估

经验公式：`最大步数 ≈ 图片数 × 100`（风格可到 150–200）。
例如 30 张风格图 → 3000–6000 步；但 CPU 很慢，建议先用
`max_steps = 图片数 × 20` 试跑看 loss 趋势，再追加。

---

## 7. 三套可直接照抄的配方

### 配方 A：SD1.5 风格 LoRA（30 张，最快上手）

```
底模        stable-diffusion-v1-5-Q8_0.gguf.lumina
Preset      SD1.5
分辨率      512        （第一次试跑可改 256）
rank / alpha 8 / 8
lr          5e-5
最大步数    2000
batch / accum 1 / 2
保存间隔    250
目标模块    默认
```

### 配方 B：SD1.5 角色 LoRA（20 张）

```
底模        stable-diffusion-v1-5-Q8_0.gguf.lumina
Preset      SD1.5
分辨率      512
rank / alpha 16 / 16
lr          1e-4
最大步数    1500
batch / accum 1 / 1
保存间隔    250
目标模块    默认
```

### 配方 C：SDXL 角色 LoRA（30 张）

```
底模        stable-diffusion-xl-base-1.0-... （fp16/fp32）
Preset      SDXL
分辨率      1024      （试跑 768）
rank / alpha 32 / 32
lr          1e-4
最大步数    2000
batch / accum 1 / 1
```

---

## 8. 训练后怎么用

生成的 checkpoint 是标准 LoRA `.safetensors`（另附 `.lumina` 压缩副本）。

* **桌面 GUI**：在 `Lumina-Artist` 的 **Generate** 页，把 LoRA 填进
  LoRA 输入框（或把文件名放进模型目录自动识别），采样时自动加载。
* **CLI / WebUI**：使用 `<lora:文件名:权重>`，例如
  `<lora:style_ink:0.8>`；SDXL Lightning 也走同一机制。
* **叠加**：`<lora:style_ink:0.7><lora:char_lin:0.8>`。
  权重 0.5–1.0；两个都过强容易糊，建议一主一辅。

---

## 9. 监控、收敛与排错

### 9.1 看 loss 曲线

* 正常：从 ~0.2 下降到 0.02–0.05 并趋稳。
* 一直很高（>0.15 不降）：lr 太大/太小、标注和图片不匹配、底模不对。
* 降得过低（<0.005）且很快：过拟合，减少步数或 rank。
* 剧烈震荡：lr 太大，降一档。

### 9.2 过拟合的典型表现

* 生成的图背景/构图和某张训练图一模一样。
* 触发词一出现就固定同一姿势/服装。
* 解决：减少步数、降低 rank、增加数据多样性、给标注加变化。

### 9.3 常见错误

| 现象 | 原因 / 解决 |
|---|---|
| `missing latent cache ... run the preprocessing step` | 没预处理，点「预处理缓存」 |
| `training a quantized base model is not supported yet` | 旧版本才有；本版本量化底模走旁路 LoRA 分支，可训练 |
| `cached text conditioning has an unexpected hidden size` | 预处理和训练用的不是同一个底模 |
| `empty dataset` / `No images found` | 目录不对、没有图片、后缀不匹配 |
| 内存不足 / 卡死 | 降分辨率、降 rank、batch=1、关掉其它程序 |
| 训练很慢 | CPU 正常现象；先用 256 试跑 |

---

## 10. CLI 命令对照（GUI 的等价操作）

```sh
# 扫描数据集（只看不写缓存）
Lumina-Artist-Train scan D:\LuminaTrain\char_lin

# 预处理（生成 .latent / .cond）
Lumina-Artist-Train preprocess --model <底模> --dataset <目录> --resolution 512 --threads 6

# 训练
Lumina-Artist-Train train --model <底模> --dataset <目录> --output <输出目录> \
    --rank 16 --alpha 16 --lr 1e-4 --steps 1500 --resolution 512 \
    --threads 6 --save-every 250 --log-every 10

# 保存 / 复用配置（GUI 的 Config 页等价）
Lumina-Artist-Train config-export my.ini --model <底模> --dataset <目录> --rank 16
Lumina-Artist-Train train --config my.ini
```

`Lumina-Artist-GUI train ...`（统一二进制）支持同一套命令。

---

## 11. 本机实测记录（2026-10，CPU 6 线程）

```sh
# 预处理（10 张 256px，约 55s）
Lumina-Artist-Train preprocess --model Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina \
    --dataset D:\A-Dataset\pokemon8 --resolution 256 --step 64 --threads 6

# 训练（fp16 底模，成功）
Lumina-Artist-Train train --model Lumina-Artist-Bin\models\stable-diffusion-v1-5-Q8_0.gguf.lumina \
    --dataset D:\A-Dataset\pokemon8 --output D:\A-Dataset\out \
    --precision fp16 --rank 4 --alpha 4 --lr 1e-4 --steps 5 --resolution 256 \
    --threads 6 --save-every 2 --log-every 1 \
    --target-modules to_q,to_k,to_v,to_out.0
# -> training done: 5 steps, last loss 0.01723
# -> 写出 lumina_lora_step2/step4 与最终 lumina_lora.safetensors(.lumina)
```

* 5 步约 3.5 分钟（含底模加载）。
* 量化底模（Q8_0）改为走旁路 LoRA 分支（route 2，不再反量化 `W_q`）；
  本轮因本机在跑其它训练，未复测。
* 推理路径未受影响：同版本 `Lumina-Artist-GUI generate` 正常出图。
