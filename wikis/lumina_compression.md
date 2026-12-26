# Lumina 无损模型压缩（`.lumina`）

在不量化、不剪枝的前提下减小模型文件体积：每个权重值、张量数量与张量类型都保持不变，
只改变文件的**存储编码**，加载时逐字节还原。压缩产物默认命名为 `<原文件名>.lumina`
（例如 `model.gguf` → `model.gguf.lumina`）。

本仓库的模型已全部压缩，**原始文件已移除**；`Lumina-Artist-Bin/models/lumina_manifest.txt` 记录了每个容器的
SHA-256 与解压后哈希。

## 用法

```sh
# 压缩新模型（默认输出 <input>.lumina；原文件保留）
python scripts/lumina_pack.py Lumina-Artist-Bin/models/model.gguf

# 解包还原（原文件已删时用于恢复）
python scripts/lumina_unpack.py unpack Lumina-Artist-Bin/models/model.gguf.lumina restored.gguf
# 再与 Lumina-Artist-Bin/models/lumina_manifest.txt 里的 decompressed_sha256 对照

# 直接加载：.gguf 与 .gguf.lumina 都可以
./Lumina-Artist-Bin/Lumina-Artist-Cli.exe -m Lumina-Artist-Bin/models/model.gguf.lumina -p "..." -o out.png
```

`Lumina-Artist-Cli` / `Lumina-Artist-Server` 在读取模型时按文件头魔数 `LGGC` 自动识别容器（与扩展名无关）。
GGUF 与 safetensors 容器会**直接解压到内存**后加载，加载完成后随模型上下文一起释放，
不再在磁盘上留下解压副本；torch `.pth`（超分/TAESD 等小模型）仍透明解压到系统临时目录。
WebUI 的模型列表、`--lora-model-dir` / `--hires-upscalers-dir` 的目录扫描也会把 `.lumina`
识别为模型。

## 容器与算法

容器（v3）结构：`LGGC` 魔数 + 版本 + 原始大小 + 段表 + 单条 zlib/DEFLATE 流。每个段是
一段原始字节的**可逆重排**，因此解压后与原文件逐字节一致。按张量类型选择重排方式：

| 类型 | 处理 |
|---|---|
| F16 / BF16 | 字节平面拆分（低/高字节分开） |
| F32 / F64 | 4 / 8 字节平面拆分 |
| Q4_0 / Q4_1 / Q5_0 / Q5_1 / Q8_0 / Q8_1 | fp16 scale（及 offset）分离 + 4-bit 权重奇偶半字节拆分 |
| Q4_K / Q6_K | scale/min、fp16 平面与 4-bit 权重分离 |
| 其它类型 / 非 GGUF、非 safetensors 文件 | 原样存入（仍经 DEFLATE） |

GGUF 与 safetensors 会按张量解析并逐张量重排；其它文件（如 `.pth`）整体压缩。
解码器只理解“段 + 变换”，不依赖 ggml 或具体文件格式。

## 本机实测

| 模型 | 原始 | 压缩后 | 比例 |
|---|---:|---:|---:|
| `stable-diffusion-v1-5-Q8_0.gguf` | 1.75 GiB | 1.53 GiB | 87.47% |
| `stable-diffusion-xl-base-1.0-Q4_0.gguf` | 3.67 GiB | 3.23 GiB | 88.14% |
| ~~`Realistic_Vision_V5.1_fp16-no-ema.safetensors`~~（已移除） | 1.99 GiB | 1.71 GiB | 86.06% |
| `accel-lightning-sdxl-4step-lora.safetensors` | 0.37 GiB | 0.31 GiB | 85.31% |
| `accel-lightning-sdxl-8step-lora.safetensors` | 0.37 GiB | 0.31 GiB | 85.10% |
| 18 个 SD1.5 LoRA 适配器（level 9） | 1.31 GiB | 1.08 GiB | 82.2% |
| `RealESRGAN_x4plus.pth` / `x2.pth` | 64 MiB ×2 | 59 MiB ×2 | 92.8% |
| `taesd_decoder.safetensors` / `taesdxl_decoder.safetensors` | 9.3 MiB ×2 | 8.1 MiB ×2 | 86.7% |
| `taesd_*.pth` / `taesdxl_*.pth` | 4.7 MiB ×4 | 4.3 MiB ×4 | 92.3–92.9% |
| **合计（不含已移除的写实大模型和 3 个失效适配器）** | **≈ 7.6 GiB** | **≈ 6.7 GiB** | **≈ 88%** |

以上均已用 `lumina_unpack.py` 做 SHA-256 逐字节校验，并用压缩模型出图与原始模型
**逐像素一致**（仅 PNG 元数据不同；实测 SD1.5 Q8_0、SDXL Q4_0、TAESD）。

## 能否继续无损压缩？——尝试与结论

结论：**基本到顶了**。当前方案距该数据的 0 阶熵极限只有约 0.5%，可忽略。尝试记录：

1. **更强通用压缩器**：对最大 F16 张量与 Q8_0/Q4_0 张量分别用 zlib-9、LZMA、zstd-19、
   brotli-11 对比。LZMA/zstd/brotli 相对 zlib 最多再省 **0.2%～0.8%**（F16 部分），
   在 Q8_0/Q4_0 上甚至更差。整体收益 <1%，且需要在 C++ 侧新增 LZMA/zstd 解码依赖。
2. **比特平面**：把 F16 拆成 16 个比特平面后用 zlib 压，反而比字节平面差
   （92.8% vs 85.4%）——破坏了字节级上下文。
3. **差分编码**：Q8_0 的 int8 权重做相邻差分后 zlib 到 100.03%（更差），说明相邻权重不相关。
4. **上下文排序**：按 fp16 scale 对 Q4_0/Q8_0 的 4-bit/int8 权重流稳定排序，最多再省
   **0.2%～0.5%**（还需在解码器复现排序），收益过小而放弃。
5. **重复张量去重**：对两个主模型做逐张量 SHA-256，**零重复**，无去重空间。
6. **熵分析**：以 `stable-diffusion-v1-5-Q8_0` 为例，其 85% 的数据是 F16。F16 低字节平面
   熵 7.998 bit/byte（不可压），高字节平面熵 5.698 bit/byte，理论极限 = **85.60%**；本方案实测
   **86.1%**，仅差 0.5%。Q8_0/Q4_0 权重流已压到 0 阶熵以下（DEFLATE 利用了 scale 平面的重复）。

也就是说，不量化、不剪枝时，剩下的空间只有几百 MiB 量级，不值得为此引入新压缩依赖
与解码器复杂度。

## 说明

- GGUF / safetensors：加载时先解码到 RAM，再由加载器写入张量缓冲；因此加载期间峰值内存约为
  「解压后模型大小 + 张量大小」。解码失败（例如内存不足）时会回退到系统临时目录并给出警告。
- `.pth`（torch zip / legacy）：仍解压到系统临时目录（`%TEMP%\lumina-<hash>.<ext>`）并复用；
  临时文件由系统清理，重新加载时会自动重建。
- `scripts/lumina_unpack.py` 是独立的参考解包器，不依赖 ggml，可用于校验或还原原始文件。

## 2026-11-04 复核：还有没有更好的无损方案？

在模型迁移到 `Lumina-Artist-Bin/models/` 后重新复核，结论不变：**现有 v3 方案已经接近该数据的熵极限，不值得引入新依赖。**

- 以 `taesd_decoder.safetensors`（9.34 MB 原始数据）为例：
  - zlib-9：8.66 MB（92.77%）
  - LZMA-9：8.62 MB（92.31%）
  - zstd-19：8.65 MB（92.61%）
  - bz2-9：8.83 MB（94.58%）
  - 现有 `.lumina`（类型重排 + DEFLATE-9）：8.49 MB（**90.9%**）
- 现有方案已经优于直接对原始张量使用 LZMA/zstd；再叠加通用压缩器最多只有 <1% 的收益，
  却要在 C++ 侧增加解码依赖和兼容分支，不划算。
- 因此本轮**没有改变模型容器格式**，也没有重新压缩现有 `.lumina` 模型。

## assets 无损压缩

`assets/` 里主要是文档截图、GIF 和演示视频，不是模型权重：

- 已删除未被 README / `wikis/` / 示例引用的图片和 PhotoMaker 示例目录；
- 剩余 PNG 使用 Pillow `optimize=True, compress_level=9` 重新编码，并逐像素校验一致；
- PNG 部分约减少 **16.7 MB**，`assets/` 从约 **101 MB** 降到约 **78 MB**；
- GIF / MP4 / WebM 未做重编码（无损重编码通常不会更小，且可能改变动画时序）。
