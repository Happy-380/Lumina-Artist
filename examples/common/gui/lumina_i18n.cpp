#include "common/gui/lumina_i18n.h"

#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace lumina::gui {
namespace {

const Strings kEnglish = {
    /* language */ "Language",
    /* theme */ "Theme",
    /* theme_system */ "System",
    /* theme_light */ "Light",
    /* theme_dark */ "Dark",
    /* browse */ "Browse...",
    /* browse_model */ "Select a model",
    /* browse_folder */ "Select a folder",
    /* refresh */ "Refresh",
    /* reset */ "Reset",
    /* exit */ "Exit",
    /* cancel */ "Cancel",
    /* close */ "Close",
    /* about */ "About",
    /* status */ "Status",
    /* ready */ "Ready.",
    /* busy */ "A task is already running...",
    /* failed */ "Failed",
    /* select_model_first */ "Select a model first.",
    /* select_dataset_first */ "Select a dataset folder first.",
    /* open_output_folder */ "Open output folder",
    /* tagline */ "Inference, LoRA training and .lumina compression",

    /* tab_generate */ "Generate",
    /* tab_compress */ "Compress",
    /* tab_train */ "Train",
    /* tab_dataset */ "Dataset",
    /* tab_config */ "Config",
    /* tab_about */ "About",

    /* route */ "Route",
    /* route_auto */ "Auto",
    /* route_sd15 */ "SD1.5",
    /* route_sdxl */ "SDXL",
    /* route_lightning */ "Lightning",
    /* route_custom */ "Custom",
    /* strategy */ "Strategy",
    /* strategy_direct */ "Direct: generate %d x %d",
    /* strategy_upscale */ "Generate %d x %d -> ESRGAN x%d -> resize to %d x %d",
    /* strategy_warn */ "Target is larger than the model's native size and no upscaler is set; tiling artifacts may appear.",
    /* large_canvas */ "Large canvas (low-res + ESRGAN)",
    /* lora */ "LoRA",
    /* lora_lightning */ "Lightning LoRA",
    /* adapters */ "Adapters (LoRA)",
    /* adapter */ "Adapter",
    /* add_adapter */ "Add adapter",
    /* remove */ "Remove",
    /* adapter_weight */ "Weight",
    /* adapter_enabled */ "Enabled",
    /* apply_template */ "Apply template",
    /* adapter_hint */ "Stack LoRA adapters on top of the base model; each weight multiplies its adapter.",
    /* no_adapters */ "(no adapters)",
    /* auto_refresh_hint */ "Auto-refresh",
    /* upscaler */ "Upscaler",
    /* preset */ "Preset",
    /* model_family */ "Model family",
    /* native_resolution */ "Native",
    /* upscaling */ "Upscaling with ESRGAN...",
    /* resizing */ "Resizing to target...",
    /* auto_detected */ "auto-detected",

    /* model */ "Diffusion model",
    /* model_hint */ "Path to a .gguf, .safetensors, .lumina or legacy checkpoint",
    /* models_folder */ "Model folder",
    /* vae_optional */ "External VAE (optional)",
    /* dataset_folder */ "Dataset folder",
    /* output_folder */ "Output folder",
    /* output_name */ "Output name",

    /* prompt */ "Prompt",
    /* negative_prompt */ "Negative prompt",
    /* generation */ "Generation",
    /* width */ "Width",
    /* height */ "Height",
    /* steps */ "Steps",
    /* seed */ "Seed",
    /* randomize */ "Randomize",
    /* cfg_scale */ "CFG scale",
    /* sampler */ "Advanced sampling",
    /* batch */ "Images",
    /* generate_image */ "Generate image",
    /* generating */ "Generating image...",
    /* image_generated */ "Image generated.",
    /* image_failed */ "Image generation failed.",
    /* model_load_failed */ "Failed to load the model.",
    /* no_model_selected */ "(no model selected)",
    /* preview */ "Preview",
    /* preview_hint */ "Generated images appear here.",

    /* img2img */ "Image-to-image (img2img)",
    /* init_image */ "Init image (optional)",
    /* init_image_hint */ "Pick an image to start from instead of pure noise.",
    /* mask_image */ "Mask (optional, white = repaint)",
    /* strength */ "Strength",
    /* clear */ "Clear",
    /* browse_image */ "Select an image",
    /* img2img_hint */ "Strength 0-1: lower keeps the init image, higher changes more. A mask enables local repainting.",

    /* training */ "Training",
    /* training_params */ "Training parameters",
    /* precision */ "Precision",
    /* cpu_threads */ "CPU threads (0 = auto)",
    /* lora_rank */ "LoRA rank",
    /* lora_alpha */ "LoRA alpha",
    /* learning_rate */ "Learning rate",
    /* max_steps */ "Max steps",
    /* batch_size */ "Batch size",
    /* gradient_accumulation */ "Gradient accumulation",
    /* resolution */ "Resolution",
    /* save_every */ "Save every (steps)",
    /* log_every */ "Log every (steps)",
    /* target_modules */ "Target modules (comma separated)",
    /* weight_decay */ "Weight decay",
    /* compress_checkpoints */ "Compress checkpoints (.lumina)",
    /* enable_bucketing */ "Aspect-ratio bucketing",
    /* caption_extension */ "Caption extension",
    /* start_training */ "Start training",
    /* stop_training */ "Stop",
    /* training_finished */ "Training finished.",
    /* training_failed */ "Training failed",
    /* training_cancelled */ "Training cancelled.",
    /* training_running */ "Training running...",
    /* export_options */ "Export after training",
    /* export_adapter */ "Save LoRA adapter separately (safetensors + .lumina)",
    /* merge_with_base */ "Merge adapter into base model",
    /* merged_name */ "Merged model file name",
    /* adapter_ready */ "Adapter: ",
    /* merged_ready */ "Merged model: ",
    /* merging */ "Merging adapter into base model...",
    /* loss */ "Loss",
    /* speed */ "Speed",
    /* step_of */ "step",
    /* elapsed */ "Elapsed",

    /* dataset_tools */ "Dataset overview",
    /* scan_dataset */ "Scan dataset",
    /* scanning */ "Scanning dataset...",
    /* dataset_empty */ "No images found. Choose a folder and scan.",
    /* samples_found */ "samples",
    /* column_image */ "Image",
    /* column_caption */ "Caption",
    /* column_size */ "Size",
    /* open_dataset_folder */ "Open dataset folder",
    /* preprocess_cache */ "Preprocess cache",
    /* preprocess_hint */ "Encode latents and text conditioning for every image (required before training).",
    /* preprocessing */ "Preprocessing dataset...",
    /* preprocess_done */ "Preprocess done: ",
    /* preprocess_failed */ "Preprocess failed: ",

    /* config */ "Configuration",
    /* import_config */ "Import config...",
    /* export_config */ "Export config...",
    /* config_loaded */ "Loaded config: ",
    /* config_load_failed */ "Config load failed: ",
    /* config_saved */ "Saved config: ",
    /* config_save_failed */ "Config save failed: ",

    /* compression */ "Lossless compression",
    /* input_model */ "Input model",
    /* level */ "Compression level",
    /* compress_lumina */ "Compress to .lumina",
    /* compressing */ "Compressing...",
    /* compressed_to */ "Compressed to ",
    /* compression_failed */ "Compression failed: ",

    /* low_memory */ "Low-memory decoding",
    /* taesd */ "TAESD decode",
    /* taesd_hint */ "Tiny autoencoder: faster and lower memory, but changes fine details.",
    /* taesd_missing */ "TAESD model not found in the model folder.",
    /* vae_tiling */ "VAE tiling",
    /* vae_tiling_hint */ "Decode in tiles: slower, only needed when memory is tight.",

    /* about_body */ "Lumina-Artist is a CPU-first stable-diffusion.cpp distribution with a desktop UI, "
                      "in-process LoRA training, an embedded WebUI and the lossless .lumina container.",
    /* maintainer */ "Maintainer",
    /* support */ "Support",
    /* license */ "License",
    /* third_party */ "Third-party libraries",
    /* third_party_note */ "Full list: README.md; licenses: thirdparty/README.md and LICENSE.",
};

const Strings kChinese = {
    /* language */ "语言",
    /* theme */ "主题",
    /* theme_system */ "跟随系统",
    /* theme_light */ "浅色",
    /* theme_dark */ "深色",
    /* browse */ "浏览...",
    /* browse_model */ "选择模型",
    /* browse_folder */ "选择文件夹",
    /* refresh */ "刷新",
    /* reset */ "重置",
    /* exit */ "退出",
    /* cancel */ "取消",
    /* close */ "关闭",
    /* about */ "关于",
    /* status */ "状态",
    /* ready */ "就绪。",
    /* busy */ "已有任务正在运行...",
    /* failed */ "失败",
    /* select_model_first */ "请先选择模型。",
    /* select_dataset_first */ "请先选择数据集文件夹。",
    /* open_output_folder */ "打开输出目录",
    /* tagline */ "推理、LoRA 训练与 .lumina 无损压缩",

    /* tab_generate */ "生成",
    /* tab_compress */ "压缩",
    /* tab_train */ "训练",
    /* tab_dataset */ "数据集",
    /* tab_config */ "配置",
    /* tab_about */ "关于",

    /* route */ "路线",
    /* route_auto */ "自动",
    /* route_sd15 */ "SD1.5",
    /* route_sdxl */ "SDXL",
    /* route_lightning */ "Lightning",
    /* route_custom */ "自定义",
    /* strategy */ "生成策略",
    /* strategy_direct */ "直接生成 %d × %d",
    /* strategy_upscale */ "低分生成 %d × %d → ESRGAN ×%d → 缩放到 %d × %d",
    /* strategy_warn */ "目标分辨率高于模型原生尺寸且未配置超分模型，可能出现重复伪影。",
    /* large_canvas */ "大画布（低分生成 + ESRGAN 超分）",
    /* lora */ "LoRA",
    /* lora_lightning */ "Lightning LoRA",
    /* adapters */ "适配器（LoRA）",
    /* adapter */ "适配器",
    /* add_adapter */ "添加适配器",
    /* remove */ "移除",
    /* adapter_weight */ "权重",
    /* adapter_enabled */ "启用",
    /* apply_template */ "应用模板",
    /* adapter_hint */ "在基座模型上叠加 LoRA 适配器，权重会乘以对应的适配器。",
    /* no_adapters */ "（暂无适配器）",
    /* auto_refresh_hint */ "自动刷新",
    /* upscaler */ "超分模型",
    /* preset */ "预设",
    /* model_family */ "模型系列",
    /* native_resolution */ "原生",
    /* upscaling */ "正在 ESRGAN 超分...",
    /* resizing */ "正在缩放到目标尺寸...",
    /* auto_detected */ "已自动识别",

    /* model */ "扩散模型",
    /* model_hint */ "支持 .gguf、.safetensors、.lumina 及旧版权重文件",
    /* models_folder */ "模型文件夹",
    /* vae_optional */ "外部 VAE（可选）",
    /* dataset_folder */ "数据集文件夹",
    /* output_folder */ "输出文件夹",
    /* output_name */ "输出名称",

    /* prompt */ "正向提示词",
    /* negative_prompt */ "负向提示词",
    /* generation */ "生成",
    /* width */ "宽度",
    /* height */ "高度",
    /* steps */ "采样步数",
    /* seed */ "随机种子",
    /* randomize */ "随机",
    /* cfg_scale */ "CFG 强度",
    /* sampler */ "高级采样设置",
    /* batch */ "张数",
    /* generate_image */ "生成图像",
    /* generating */ "正在生成图像...",
    /* image_generated */ "图像已生成。",
    /* image_failed */ "图像生成失败。",
    /* model_load_failed */ "模型加载失败。",
    /* no_model_selected */ "（未选择模型）",
    /* preview */ "预览",
    /* preview_hint */ "生成的图像会显示在这里。",

    /* img2img */ "图生图（img2img）",
    /* init_image */ "初始图像（可选）",
    /* init_image_hint */ "选择一张图作为起点，而不是从纯噪声开始。",
    /* mask_image */ "蒙版（可选，白色 = 重绘）",
    /* strength */ "重绘强度",
    /* clear */ "清除",
    /* browse_image */ "选择图像",
    /* img2img_hint */ "强度 0-1：越小越接近原图，越大改动越多；指定蒙版可局部重绘。",

    /* training */ "训练",
    /* training_params */ "训练参数",
    /* precision */ "精度",
    /* cpu_threads */ "CPU 线程数（0 = 自动）",
    /* lora_rank */ "LoRA 秩",
    /* lora_alpha */ "LoRA alpha",
    /* learning_rate */ "学习率",
    /* max_steps */ "最大步数",
    /* batch_size */ "批次大小",
    /* gradient_accumulation */ "梯度累积",
    /* resolution */ "分辨率",
    /* save_every */ "保存间隔（步）",
    /* log_every */ "日志间隔（步）",
    /* target_modules */ "目标模块（逗号分隔）",
    /* weight_decay */ "权重衰减",
    /* compress_checkpoints */ "压缩检查点（.lumina）",
    /* enable_bucketing */ "宽高比分桶",
    /* caption_extension */ "标注文件后缀",
    /* start_training */ "开始训练",
    /* stop_training */ "停止",
    /* training_finished */ "训练完成。",
    /* training_failed */ "训练失败",
    /* training_cancelled */ "训练已取消。",
    /* training_running */ "正在训练...",
    /* export_options */ "训练后导出",
    /* export_adapter */ "单独导出 LoRA 适配器（safetensors + .lumina）",
    /* merge_with_base */ "将适配器合并进基座模型",
    /* merged_name */ "合并模型文件名",
    /* adapter_ready */ "适配器：",
    /* merged_ready */ "合并模型：",
    /* merging */ "正在将适配器合并进基座模型...",
    /* loss */ "损失",
    /* speed */ "速度",
    /* step_of */ "步",
    /* elapsed */ "已用时",

    /* dataset_tools */ "数据集概览",
    /* scan_dataset */ "扫描数据集",
    /* scanning */ "正在扫描数据集...",
    /* dataset_empty */ "未找到图像，请选择文件夹后扫描。",
    /* samples_found */ "个样本",
    /* column_image */ "图像",
    /* column_caption */ "标注",
    /* column_size */ "尺寸",
    /* open_dataset_folder */ "打开数据集目录",
    /* preprocess_cache */ "预处理缓存",
    /* preprocess_hint */ "为每张图片预编码 latent 与文本条件（训练前必须执行）。",
    /* preprocessing */ "正在预处理数据集...",
    /* preprocess_done */ "预处理完成：",
    /* preprocess_failed */ "预处理失败：",

    /* config */ "配置",
    /* import_config */ "导入配置...",
    /* export_config */ "导出配置...",
    /* config_loaded */ "已加载配置：",
    /* config_load_failed */ "配置加载失败：",
    /* config_saved */ "已保存配置：",
    /* config_save_failed */ "配置保存失败：",

    /* compression */ "无损压缩",
    /* input_model */ "输入模型",
    /* level */ "压缩级别",
    /* compress_lumina */ "压缩为 .lumina",
    /* compressing */ "正在压缩...",
    /* compressed_to */ "已压缩至 ",
    /* compression_failed */ "压缩失败：",

    /* low_memory */ "低内存解码",
    /* taesd */ "TAESD 解码",
    /* taesd_hint */ "微型解码器：更快、更省内存，但会改变细节。",
    /* taesd_missing */ "模型文件夹中未找到 TAESD 模型。",
    /* vae_tiling */ "VAE 分块",
    /* vae_tiling_hint */ "分块解码：更慢，仅在内存紧张时使用。",

    /* about_body */ "Lumina-Artist 是以 CPU 为先的 stable-diffusion.cpp 发行版，包含桌面 UI、"
                      "进程内 LoRA 训练、内嵌 WebUI 与 .lumina 无损容器。",
    /* maintainer */ "维护者",
    /* support */ "支持",
    /* license */ "许可证",
    /* third_party */ "第三方库",
    /* third_party_note */ "完整列表见 README.md；许可见 thirdparty/README.md 与 LICENSE。",
};

Lang g_lang = Lang::English;

}  // namespace

Lang system_lang() {
#ifdef _WIN32
    const LANGID id = GetUserDefaultUILanguage();
    if (PRIMARYLANGID(id) == LANG_CHINESE) {
        return Lang::Chinese;
    }
#endif
    return Lang::English;
}

Lang detect_lang() {
    const char* value = std::getenv("LUMINA_LANG");
    if (value != nullptr) {
        if (std::strncmp(value, "zh", 2) == 0) return Lang::Chinese;
        if (std::strncmp(value, "en", 2) == 0) return Lang::English;
    }
    return system_lang();
}

Lang current_lang() {
    return g_lang;
}

void set_lang(Lang lang) {
    g_lang = lang;
}

const char* lang_code(Lang lang) {
    return lang == Lang::Chinese ? "zh" : "en";
}

const char* lang_display_name(Lang lang) {
    return lang == Lang::Chinese ? "\xE4\xB8\xAD\xE6\x96\x87" : "English";
}

const Strings& tr() {
    return g_lang == Lang::Chinese ? kChinese : kEnglish;
}

}  // namespace lumina::gui
