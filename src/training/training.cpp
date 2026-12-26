#include "training.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "core/ggml_extend.h"
#include "core/ggml_extend_backend.h"
#include "core/ggml_runner.h"
#include "ggml-cpu.h"
#include "core/util.h"
#include "model.h"
#include "model/adapter/lora_ops.h"
#include "model/diffusion/unet.hpp"
#include "model_io/lumina_io.h"
#include "model_io/safetensors_io.h"
#include "model_loader.h"
#include "stable-diffusion.h"

namespace fs = std::filesystem;

namespace lumina {

// ---------------------------------------------------------------------------
// Precision helpers
// ---------------------------------------------------------------------------

const char* train_precision_name(TrainPrecision precision) {
    switch (precision) {
        case TrainPrecision::FP32: return "fp32";
        case TrainPrecision::FP16: return "fp16";
        case TrainPrecision::INT8: return "int8";
        case TrainPrecision::INT4: return "int4";
    }
    return "unknown";
}

bool train_precision_from_string(const std::string& value, TrainPrecision& out) {
    std::string v = value;
    std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return (char) std::tolower(c); });
    if (v == "fp32" || v == "f32" || v == "float32") {
        out = TrainPrecision::FP32;
        return true;
    }
    if (v == "fp16" || v == "f16" || v == "float16" || v == "half") {
        out = TrainPrecision::FP16;
        return true;
    }
    if (v == "int8" || v == "q8" || v == "q8_0") {
        out = TrainPrecision::INT8;
        return true;
    }
    if (v == "int4" || v == "q4" || v == "q4_0") {
        out = TrainPrecision::INT4;
        return true;
    }
    return false;
}

ggml_type train_base_weight_type(TrainPrecision precision) {
    switch (precision) {
        case TrainPrecision::FP32: return GGML_TYPE_F32;
        case TrainPrecision::FP16: return GGML_TYPE_F16;
        case TrainPrecision::INT8: return GGML_TYPE_Q8_0;
        case TrainPrecision::INT4: return GGML_TYPE_Q4_0;
    }
    return GGML_TYPE_F16;
}

ggml_type train_compute_type(TrainPrecision precision) {
    // INT8 / INT4 only quantize the frozen base; the trainable and activation
    // tensors stay F32 for numerically stable gradients.
    (void) precision;
    return GGML_TYPE_F32;
}

// ---------------------------------------------------------------------------
// Dataset scanning
// ---------------------------------------------------------------------------

static bool is_image_extension(const std::string& ext) {
    std::string e = ext;
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return (char) std::tolower(c); });
    return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".webp" || e == ".bmp";
}

static void read_be32(const uint8_t* p, uint32_t& v) {
    v = ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | (uint32_t) p[3];
}

// Minimal image size probe for the formats the project already handles. The
// dataset scanner only needs dimensions for aspect-ratio bucketing.
static bool probe_image_size(const std::string& path, int& width, int& height) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f.is_open()) {
        return false;
    }
    uint8_t sig[8] = { 0 };
    f.read(reinterpret_cast<char*>(sig), sizeof(sig));
    if (f.gcount() < 4) {
        return false;
    }
    if (sig[0] == 0x89 && sig[1] == 'P' && sig[2] == 'N' && sig[3] == 'G') {
        // After the 8-byte signature: 4-byte chunk length, "IHDR", then width/height.
        uint8_t buf[8] = { 0 };
        f.seekg(16);
        f.read(reinterpret_cast<char*>(buf), 8);
        if (f.gcount() < 8) return false;
        uint32_t w = ((uint32_t) buf[0] << 24) | ((uint32_t) buf[1] << 16) | ((uint32_t) buf[2] << 8) | buf[3];
        uint32_t h = ((uint32_t) buf[4] << 24) | ((uint32_t) buf[5] << 16) | ((uint32_t) buf[6] << 8) | buf[7];
        width  = (int) w;
        height = (int) h;
        return width > 0 && height > 0;
    }
    if (sig[0] == 'B' && sig[1] == 'M') {
        uint8_t buf[18] = { 0 };
        f.seekg(0);
        f.read(reinterpret_cast<char*>(buf), 26);
        if (f.gcount() < 26) return false;
        width  = (int) (buf[18] | (buf[19] << 8) | (buf[20] << 16) | (buf[21] << 24));
        height = (int) (buf[22] | (buf[23] << 8) | (buf[24] << 16) | (buf[25] << 24));
        return width > 0 && height > 0;
    }
    if (sig[0] == 0xFF && sig[1] == 0xD8) {
        // JPEG: walk the marker segments until a start-of-frame.
        f.seekg(2);
        while (f.good()) {
            int marker = f.get();
            if (marker != 0xFF) {
                continue;
            }
            int code = f.get();
            while (code == 0xFF) {
                code = f.get();
            }
            if (code == 0xD8 || code == 0x01 || (code >= 0xD0 && code <= 0xD7)) {
                continue;
            }
            uint8_t lenb[2];
            f.read(reinterpret_cast<char*>(lenb), 2);
            if (f.gcount() < 2) break;
            const int len = (lenb[0] << 8) | lenb[1];
            if (code >= 0xC0 && code <= 0xCF && code != 0xC4 && code != 0xC8 && code != 0xCC) {
                uint8_t info[5];
                f.read(reinterpret_cast<char*>(info), 5);
                if (f.gcount() < 5) break;
                height = (info[1] << 8) | info[2];
                width  = (info[3] << 8) | info[4];
                return width > 0 && height > 0;
            }
            f.seekg(len - 2, std::ios::cur);
        }
        return false;
    }
    return false;
}

static std::string read_caption(const fs::path& image_path, const std::string& caption_extension) {
    fs::path base = image_path;
    base.replace_extension(caption_extension);
    std::error_code ec;
    if (fs::exists(base, ec) && !ec) {
        std::ifstream f(fs::u8path(base.string()), std::ios::binary);
        if (f.is_open()) {
            std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            text.erase(text.find_last_not_of(" \t\r\n") + 1);
            return text;
        }
    }
    // Fall back to a .json sidecar carrying a "caption" (or "prompt") field.
    fs::path json_path = image_path;
    json_path.replace_extension(".json");
    if (fs::exists(json_path, ec) && !ec) {
        std::ifstream f(fs::u8path(json_path.string()), std::ios::binary);
        if (f.is_open()) {
            std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            for (const char* key : { "\"caption\"", "\"prompt\"", "\"text\"" }) {
                const size_t at = text.find(key);
                if (at == std::string::npos) continue;
                const size_t colon = text.find(':', at);
                const size_t q1    = text.find('"', colon + 1);
                if (colon == std::string::npos || q1 == std::string::npos) continue;
                const size_t q2 = text.find('"', q1 + 1);
                if (q2 == std::string::npos) continue;
                return text.substr(q1 + 1, q2 - q1 - 1);
            }
        }
    }
    return std::string();
}

std::vector<DatasetSampleInfo> scan_dataset(const std::string& dataset_dir,
                                            const std::string& caption_extension,
                                            std::string* error) {
    std::vector<DatasetSampleInfo> samples;
    std::error_code ec;
    if (!fs::exists(fs::u8path(dataset_dir), ec) || ec) {
        if (error) *error = "dataset directory does not exist: " + dataset_dir;
        return samples;
    }
    for (auto it = fs::recursive_directory_iterator(fs::u8path(dataset_dir), fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file(ec) || ec) continue;
        const fs::path path = it->path();
        if (!is_image_extension(path.extension().string())) {
            continue;
        }
        DatasetSampleInfo info;
        info.image_path = path.string();
        info.caption    = read_caption(path, caption_extension);
        probe_image_size(info.image_path, info.width, info.height);
        samples.push_back(std::move(info));
    }
    std::sort(samples.begin(), samples.end(), [](const DatasetSampleInfo& a, const DatasetSampleInfo& b) {
        return a.image_path < b.image_path;
    });
    if (samples.empty() && error) {
        *error = "no images found in dataset directory: " + dataset_dir;
    }
    return samples;
}

// ---------------------------------------------------------------------------
// Training configuration files
// ---------------------------------------------------------------------------

namespace {

std::string trim_copy(const std::string& value) {
    const size_t begin = value.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        return std::string();
    }
    const size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(begin, end - begin + 1);
}

std::string to_lower_copy(const std::string& value) {
    std::string out = value;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return (char) std::tolower(c); });
    return out;
}

bool parse_bool(const std::string& value) {
    const std::string v = to_lower_copy(value);
    return v == "1" || v == "true" || v == "yes" || v == "on";
}

std::vector<std::string> split_commas_safe(const std::string& value) {
    std::vector<std::string> out;
    std::string current;
    for (char c : value) {
        if (c == ',') {
            const std::string item = trim_copy(current);
            if (!item.empty()) out.push_back(item);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    const std::string item = trim_copy(current);
    if (!item.empty()) out.push_back(item);
    return out;
}

std::string join_commas(const std::vector<std::string>& values) {
    std::string out;
    for (size_t i = 0; i < values.size(); ++i) {
        if (i != 0) out += ",";
        out += values[i];
    }
    return out;
}

}  // namespace

bool save_training_config(const TrainingConfig& config, const std::string& path, std::string* error) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f.is_open()) {
        if (error) *error = "cannot write config '" + path + "'";
        return false;
    }
    f << "# Lumina-Artist training configuration\n";
    f << "model_path = " << config.model_path << "\n";
    f << "vae_path = " << config.vae_path << "\n";
    f << "dataset_dir = " << config.dataset_dir << "\n";
    f << "output_dir = " << config.output_dir << "\n";
    f << "output_name = " << config.output_name << "\n";
    f << "resolution = " << config.resolution << "\n";
    f << "enable_bucketing = " << (config.enable_bucketing ? "true" : "false") << "\n";
    f << "bucket_step = " << config.bucket_step << "\n";
    f << "caption_extension = " << config.caption_extension << "\n";
    f << "precision = " << train_precision_name(config.precision) << "\n";
    f << "lora_rank = " << config.lora_rank << "\n";
    f << "lora_alpha = " << config.lora_alpha << "\n";
    f << "target_modules = " << join_commas(config.target_modules) << "\n";
    f << "offset_noise = " << config.offset_noise << "\n";
    f << "min_snr_gamma = " << config.min_snr_gamma << "\n";
    f << "batch_size = " << config.batch_size << "\n";
    f << "gradient_accumulation = " << config.gradient_accumulation << "\n";
    f << "max_steps = " << config.max_steps << "\n";
    f << "learning_rate = " << config.learning_rate << "\n";
    f << "weight_decay = " << config.weight_decay << "\n";
    f << "adam_beta1 = " << config.adam_beta1 << "\n";
    f << "adam_beta2 = " << config.adam_beta2 << "\n";
    f << "adam_eps = " << config.adam_eps << "\n";
    f << "warmup_steps = " << config.warmup_steps << "\n";
    f << "max_grad_norm = " << config.max_grad_norm << "\n";
    f << "seed = " << config.seed << "\n";
    f << "num_threads = " << config.num_threads << "\n";
    f << "shuffle = " << (config.shuffle ? "true" : "false") << "\n";
    f << "save_every_steps = " << config.save_every_steps << "\n";
    f << "log_every_steps = " << config.log_every_steps << "\n";
    f << "compress_checkpoint = " << (config.compress_checkpoint ? "true" : "false") << "\n";
    f << "lumina_level = " << config.lumina_level << "\n";
    f << "export_adapter = " << (config.export_adapter ? "true" : "false") << "\n";
    f << "merge_with_base = " << (config.merge_with_base ? "true" : "false") << "\n";
    f << "merged_output_name = " << config.merged_output_name << "\n";
    return f.good();
}

bool load_training_config(const std::string& path, TrainingConfig& config, std::string* error) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f.is_open()) {
        if (error) *error = "cannot open config '" + path + "'";
        return false;
    }
    std::string line;
    while (std::getline(f, line)) {
        const std::string trimmed = trim_copy(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') {
            continue;
        }
        const size_t eq = trimmed.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key   = to_lower_copy(trim_copy(trimmed.substr(0, eq)));
        const std::string value = trim_copy(trimmed.substr(eq + 1));
        if (key == "model_path") config.model_path = value;
        else if (key == "vae_path") config.vae_path = value;
        else if (key == "dataset_dir") config.dataset_dir = value;
        else if (key == "output_dir") config.output_dir = value;
        else if (key == "output_name") config.output_name = value;
        else if (key == "resolution") config.resolution = std::atoi(value.c_str());
        else if (key == "enable_bucketing") config.enable_bucketing = parse_bool(value);
        else if (key == "bucket_step") config.bucket_step = std::atoi(value.c_str());
        else if (key == "caption_extension") config.caption_extension = value;
        else if (key == "precision") train_precision_from_string(value, config.precision);
        else if (key == "lora_rank") config.lora_rank = std::atoi(value.c_str());
        else if (key == "lora_alpha") config.lora_alpha = std::strtof(value.c_str(), nullptr);
        else if (key == "target_modules") config.target_modules = split_commas_safe(value);
        else if (key == "offset_noise" || key == "noise_offset") config.offset_noise = std::strtof(value.c_str(), nullptr);
        else if (key == "min_snr_gamma") config.min_snr_gamma = std::strtof(value.c_str(), nullptr);
        else if (key == "batch_size") config.batch_size = std::atoi(value.c_str());
        else if (key == "gradient_accumulation") config.gradient_accumulation = std::atoi(value.c_str());
        else if (key == "max_steps") config.max_steps = std::atoi(value.c_str());
        else if (key == "learning_rate") config.learning_rate = std::strtof(value.c_str(), nullptr);
        else if (key == "weight_decay") config.weight_decay = std::strtof(value.c_str(), nullptr);
        else if (key == "adam_beta1") config.adam_beta1 = std::strtof(value.c_str(), nullptr);
        else if (key == "adam_beta2") config.adam_beta2 = std::strtof(value.c_str(), nullptr);
        else if (key == "adam_eps") config.adam_eps = std::strtof(value.c_str(), nullptr);
        else if (key == "warmup_steps") config.warmup_steps = std::atoi(value.c_str());
        else if (key == "max_grad_norm") config.max_grad_norm = std::strtof(value.c_str(), nullptr);
        else if (key == "seed") config.seed = std::atoi(value.c_str());
        else if (key == "num_threads" || key == "threads") config.num_threads = std::atoi(value.c_str());
        else if (key == "shuffle") config.shuffle = parse_bool(value);
        else if (key == "save_every_steps") config.save_every_steps = std::atoi(value.c_str());
        else if (key == "log_every_steps") config.log_every_steps = std::atoi(value.c_str());
        else if (key == "compress_checkpoint") config.compress_checkpoint = parse_bool(value);
        else if (key == "lumina_level") config.lumina_level = std::atoi(value.c_str());
        else if (key == "export_adapter") config.export_adapter = parse_bool(value);
        else if (key == "merge_with_base") config.merge_with_base = parse_bool(value);
        else if (key == "merged_output_name") config.merged_output_name = value;
    }
    return true;
}

bool is_training_config_path(const std::string& path) {
    std::string ext = to_lower_copy(fs::u8path(path).extension().string());
    return ext == ".ini" || ext == ".conf" || ext == ".cfg" || ext == ".txt" || ext == ".lumina-train";
}

// ---------------------------------------------------------------------------
// Trainable LoRA adapter
// ---------------------------------------------------------------------------

namespace {

struct LoraTensorPair {
    ggml_tensor* down = nullptr;
    ggml_tensor* up   = nullptr;
    float scale       = 1.0f;
    int64_t rank      = 0;
};

class TrainableLoraAdapter : public WeightAdapter {
public:
    std::map<std::string, LoraTensorPair> entries;
    std::vector<ggml_tensor*> params;

    ggml_tensor* patch_weight(ggml_context* ctx,
                              ggml_backend_t backend,
                              ggml_tensor* weight,
                              const std::string& weight_name) override {
        auto it = entries.find(weight_name);
        if (it == entries.end()) {
            return weight;
        }
        ggml_tensor* diff = lora_delta(ctx, it->second, weight);
        if (weight->type != GGML_TYPE_F32 && weight->type != GGML_TYPE_F16) {
            weight = ggml_ext_cast_f32(ctx, backend, weight);
        }
        return ggml_add(ctx, weight, diff);
    }

    ggml_tensor* forward_with_lora(ggml_context* ctx,
                                   ggml_backend_t backend,
                                   ggml_tensor* x,
                                   ggml_tensor* w,
                                   ggml_tensor* b,
                                   const std::string& prefix,
                                   ForwardParams forward_params) override {
        if (b != nullptr) {
            b = patch_weight(ctx, backend, b, prefix + "bias");
        }

        auto it = entries.find(prefix + "weight");
        // Route 2: when the frozen base weight is block-quantized, keep it on
        // the normal inference matmul path and add the low-rank branch as a
        // separate term:  y = W_q . x  +  scale * B . (A . x).
        // This avoids materializing a dequantized F32 copy of W_q (which the
        // autograd graph cannot reliably handle for block-quantized types).
        if (it != entries.end() && ggml_is_quantized(w->type)) {
            ggml_tensor* delta = lora_delta(ctx, it->second, w);
            if (forward_params.op_type == ForwardParams::op_type_t::OP_LINEAR) {
                ggml_tensor* base   = ggml_ext_linear(ctx, x, w, b,
                                                      forward_params.linear.force_prec_f32,
                                                      forward_params.linear.scale);
                ggml_tensor* branch = ggml_ext_linear(ctx, x, delta, nullptr,
                                                      forward_params.linear.force_prec_f32,
                                                      forward_params.linear.scale);
                return ggml_add(ctx, base, branch);
            }
            ggml_tensor* base   = ggml_ext_conv_2d(ctx,
                                                   x,
                                                   w,
                                                   b,
                                                   forward_params.conv2d.s0,
                                                   forward_params.conv2d.s1,
                                                   forward_params.conv2d.p0,
                                                   forward_params.conv2d.p1,
                                                   forward_params.conv2d.d0,
                                                   forward_params.conv2d.d1,
                                                   forward_params.conv2d.direct,
                                                   forward_params.conv2d.circular_x,
                                                   forward_params.conv2d.circular_y,
                                                   forward_params.conv2d.scale);
            ggml_tensor* branch = ggml_ext_conv_2d(ctx,
                                                   x,
                                                   delta,
                                                   nullptr,
                                                   forward_params.conv2d.s0,
                                                   forward_params.conv2d.s1,
                                                   forward_params.conv2d.p0,
                                                   forward_params.conv2d.p1,
                                                   forward_params.conv2d.d0,
                                                   forward_params.conv2d.d1,
                                                   forward_params.conv2d.direct,
                                                   forward_params.conv2d.circular_x,
                                                   forward_params.conv2d.circular_y,
                                                   forward_params.conv2d.scale);
            return ggml_add(ctx, base, branch);
        }

        w = patch_weight(ctx, backend, w, prefix + "weight");
        if (forward_params.op_type == ForwardParams::op_type_t::OP_LINEAR) {
            return ggml_ext_linear(ctx, x, w, b, forward_params.linear.force_prec_f32, forward_params.linear.scale);
        }
        return ggml_ext_conv_2d(ctx,
                                x,
                                w,
                                b,
                                forward_params.conv2d.s0,
                                forward_params.conv2d.s1,
                                forward_params.conv2d.p0,
                                forward_params.conv2d.p1,
                                forward_params.conv2d.d0,
                                forward_params.conv2d.d1,
                                forward_params.conv2d.direct,
                                forward_params.conv2d.circular_x,
                                forward_params.conv2d.circular_y,
                                forward_params.conv2d.scale);
    }

    ggml_tensor* add_lora_to_output(ggml_context* ctx,
                                    ggml_backend_t backend,
                                    ggml_tensor* x,
                                    ggml_tensor* w,
                                    ggml_tensor* output,
                                    const std::string& prefix,
                                    ForwardParams forward_params) override {
        (void) ctx;
        (void) backend;
        (void) x;
        (void) w;
        (void) prefix;
        (void) forward_params;
        return output;
    }

    size_t get_extra_graph_size() override {
        return 0;
    }

private:
    // Merged low-rank update, reshaped to `weight` and scaled by alpha/rank.
    // The result is always F32 and has the same logical shape as `weight`.
    static ggml_tensor* lora_delta(ggml_context* ctx, const LoraTensorPair& lora, ggml_tensor* weight) {
        ggml_tensor* diff = ggml_ext_merge_lora(ctx, lora.down, lora.up);
        if (!ggml_are_same_shape(diff, weight)) {
            diff = ggml_reshape(ctx, diff, weight);
        }
        return ggml_ext_scale(ctx, diff, lora.scale, false);
    }
};

// ---------------------------------------------------------------------------
// AdamW (host side)
// ---------------------------------------------------------------------------

struct AdamState {
    std::vector<float> m;
    std::vector<float> v;
};

void host_adamw(float* param,
                const float* grad,
                AdamState& state,
                size_t n,
                float lr,
                float beta1,
                float beta2,
                float eps,
                float weight_decay,
                float bias_correction1,
                float bias_correction2) {
    for (size_t i = 0; i < n; ++i) {
        const float g = grad[i];
        state.m[i] = beta1 * state.m[i] + (1.0f - beta1) * g;
        state.v[i] = beta2 * state.v[i] + (1.0f - beta2) * g * g;
        const float m_hat = state.m[i] / bias_correction1;
        const float v_hat = state.v[i] / bias_correction2;
        param[i] -= lr * (m_hat / (std::sqrt(v_hat) + eps) + weight_decay * param[i]);
    }
}

// ---------------------------------------------------------------------------
// Latent / conditioning cache
// ---------------------------------------------------------------------------

struct CacheSample {
    DatasetSampleInfo info;
    std::vector<float> latent;  // VAE latent, ggml order [W, H, C]
    int64_t latent_shape[3] = { 0, 0, 0 };
    std::vector<float> cond;    // text conditioning [tokens, dim]
    int64_t cond_shape[2] = { 0, 0 };
};

bool load_latent_file(const std::string& path, CacheSample& sample) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f.is_open()) {
        return false;
    }
    char magic[4] = { 0 };
    f.read(magic, 4);
    if (f.gcount() < 4 || std::memcmp(magic, "LAT1", 4) != 0) {
        return false;
    }
    int32_t shape[3] = { 0, 0, 0 };
    f.read(reinterpret_cast<char*>(shape), sizeof(shape));
    if (shape[0] <= 0 || shape[1] <= 0 || shape[2] <= 0) {
        return false;
    }
    const size_t n = (size_t) shape[0] * shape[1] * shape[2];
    sample.latent.resize(n);
    f.read(reinterpret_cast<char*>(sample.latent.data()), static_cast<std::streamsize>(n * sizeof(float)));
    if ((size_t) f.gcount() != n * sizeof(float)) {
        return false;
    }
    sample.latent_shape[0] = shape[0];
    sample.latent_shape[1] = shape[1];
    sample.latent_shape[2] = shape[2];
    return true;
}

bool load_cond_file(const std::string& path, CacheSample& sample) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f.is_open()) {
        return false;
    }
    char magic[4] = { 0 };
    f.read(magic, 4);
    if (f.gcount() < 4 || std::memcmp(magic, "CON1", 4) != 0) {
        return false;
    }
    int32_t shape[2] = { 0, 0 };
    f.read(reinterpret_cast<char*>(shape), sizeof(shape));
    if (shape[0] <= 0 || shape[1] <= 0) {
        return false;
    }
    const size_t n = (size_t) shape[0] * shape[1];
    sample.cond.resize(n);
    f.read(reinterpret_cast<char*>(sample.cond.data()), static_cast<std::streamsize>(n * sizeof(float)));
    if ((size_t) f.gcount() != n * sizeof(float)) {
        return false;
    }
    sample.cond_shape[0] = shape[0];
    sample.cond_shape[1] = shape[1];
    return true;
}

bool load_cache(const std::string& dataset_dir,
                const std::vector<DatasetSampleInfo>& scanned,
                std::vector<CacheSample>& out,
                std::string* error) {
    for (const DatasetSampleInfo& info : scanned) {
        fs::path base = fs::u8path(info.image_path);
        fs::path latent_path = base;
        latent_path.replace_extension(".latent");
        fs::path cond_path = base;
        cond_path.replace_extension(".cond");

        CacheSample sample;
        sample.info = info;
        if (!load_latent_file(latent_path.string(), sample)) {
            if (error) {
                *error = "missing latent cache '" + latent_path.string() +
                         "'; run the preprocessing step before training";
            }
            return false;
        }
        if (!load_cond_file(cond_path.string(), sample)) {
            if (error) {
                *error = "missing text conditioning cache '" + cond_path.string() +
                         "'; run the preprocessing step before training";
            }
            return false;
        }
        out.push_back(std::move(sample));
    }
    (void) dataset_dir;
    return !out.empty();
}

// ---------------------------------------------------------------------------
// LoRA initialization / saving
// ---------------------------------------------------------------------------

bool name_matches_target(const std::string& name, const std::vector<std::string>& targets) {
    if (!ends_with(name, ".weight")) {
        return false;
    }
    if (targets.empty()) {
        return true;
    }
    for (const std::string& target : targets) {
        if (name.find(target) != std::string::npos) {
            return true;
        }
    }
    return false;
}

void create_lora_for_param(ggml_context* ctx,
                           const std::string& name,
                           ggml_tensor* weight,
                           int rank,
                           float alpha,
                           TrainableLoraAdapter& adapter,
                           std::mt19937& rng) {
    const int n_dims = ggml_n_dims(weight);
    if (n_dims != 2 && n_dims != 4) {
        return;
    }
    if (weight->type == GGML_TYPE_I8) {
        return;  // tensor-wise int8 path is inference only
    }
    LoraTensorPair pair;
    pair.rank  = rank;
    pair.scale = alpha / (float) rank;
    if (n_dims == 2) {
        const int64_t in  = weight->ne[0];
        const int64_t out = weight->ne[1];
        pair.down = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, in, rank);
        pair.up   = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, rank, out);
    } else {
        const int64_t kw  = weight->ne[0];
        const int64_t kh  = weight->ne[1];
        const int64_t in  = weight->ne[2];
        const int64_t out = weight->ne[3];
        pair.down = ggml_new_tensor_4d(ctx, GGML_TYPE_F32, kw, kh, in, rank);
        pair.up   = ggml_new_tensor_4d(ctx, GGML_TYPE_F32, 1, 1, rank, out);
    }

    ggml_set_param(pair.down);
    ggml_set_param(pair.up);
    ggml_set_name(pair.down, (name + ".lora_down").c_str());
    ggml_set_name(pair.up, (name + ".lora_up").c_str());
    adapter.params.push_back(pair.down);
    adapter.params.push_back(pair.up);
    adapter.entries[name] = pair;
    (void) rng;
}

bool write_safetensors_lora(const std::string& path,
                            const std::vector<std::pair<std::string, std::pair<std::vector<int64_t>, std::vector<float>>>>& tensors,
                            std::string* error) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f.is_open()) {
        if (error) *error = "cannot write LoRA checkpoint '" + path + "'";
        return false;
    }

    std::string header = "{";
    uint64_t offset    = 0;
    bool first         = true;
    for (const auto& entry : tensors) {
        const std::string& name = entry.first;
        const auto& shape       = entry.second.first;
        const size_t bytes      = entry.second.second.size() * sizeof(float);
        if (!first) header += ",";
        first = false;
        header += "\"" + name + "\":{\"dtype\":\"F32\",\"shape\":[";
        for (size_t i = shape.size(); i-- > 0;) {
            header += std::to_string(shape[i]);
            if (i != 0) header += ",";
        }
        header += "],\"data_offsets\":[" + std::to_string(offset) + "," + std::to_string(offset + bytes) + "]}";
        offset += bytes;
    }
    header += "}";
    while (header.size() % 8 != 0) {
        header.push_back(' ');
    }

    uint64_t header_size = header.size();
    f.write(reinterpret_cast<const char*>(&header_size), 8);
    f.write(header.data(), static_cast<std::streamsize>(header.size()));
    for (const auto& entry : tensors) {
        f.write(reinterpret_cast<const char*>(entry.second.second.data()),
                static_cast<std::streamsize>(entry.second.second.size() * sizeof(float)));
    }
    return f.good();
}

}  // namespace

// ---------------------------------------------------------------------------
// Detection of UNet config
// ---------------------------------------------------------------------------

static bool detect_unet_config(ModelLoader& loader, SDVersion& version, UNetConfig& config) {
    const auto& map = loader.get_tensor_storage_map();
    version         = loader.get_sd_version();
    if (!sd_version_is_unet(version)) {
        return false;
    }
    config = UNetConfig::detect_from_weights(map, "model.diffusion_model", version);
    return true;
}

// ---------------------------------------------------------------------------
// Main training entry point
// ---------------------------------------------------------------------------

TrainingResult train_lora(const TrainingConfig& config, const TrainingCallback& callback) {
    TrainingResult result;
    auto fail = [&](const std::string& message) {
        result.ok    = false;
        result.error = message;
        LOG_ERROR("[train] %s", message.c_str());
        return result;
    };

    if (config.model_path.empty()) {
        return fail("no diffusion model path was provided");
    }
    if (config.lora_rank <= 0) {
        return fail("lora rank must be positive");
    }
    // Sanitize the high-resolution training knobs once; invalid values simply
    // disable the corresponding feature instead of aborting a long run.
    const float offset_noise = (std::isfinite(config.offset_noise) && config.offset_noise > 0.0f)
                                   ? config.offset_noise
                                   : 0.0f;
    const float min_snr_gamma = (std::isfinite(config.min_snr_gamma) && config.min_snr_gamma > 0.0f)
                                    ? config.min_snr_gamma
                                    : 0.0f;
    if (config.offset_noise != 0.0f && offset_noise == 0.0f) {
        LOG_WARN("[train] ignoring invalid offset_noise %.4f", config.offset_noise);
    }
    if (config.min_snr_gamma != 0.0f && min_snr_gamma == 0.0f) {
        LOG_WARN("[train] ignoring invalid min_snr_gamma %.4f", config.min_snr_gamma);
    }
    LOG_INFO("[train] high-res aids: offset_noise=%.3f, min_snr_gamma=%.3f", offset_noise, min_snr_gamma);

    // ggml's backward builder rejects in-place views, so build the forward graph
    // without them for the duration of the training run.
    ggml_set_inplace_enabled(false);

    std::string scan_error;
    std::vector<DatasetSampleInfo> scanned = scan_dataset(config.dataset_dir, config.caption_extension, &scan_error);
    if (scanned.empty()) {
        return fail(scan_error.empty() ? std::string("empty dataset") : scan_error);
    }

    std::vector<CacheSample> samples;
    std::string cache_error;
    if (!load_cache(config.dataset_dir, scanned, samples, &cache_error)) {
        return fail(cache_error);
    }

    int n_threads = config.num_threads > 0 ? config.num_threads : sd_get_num_threads();

    // ---- Load frozen UNet weights -----------------------------------------
    ModelLoader loader;
    loader.set_n_threads(n_threads);
    if (!loader.init_from_file_and_convert_name(config.model_path)) {
        return fail("failed to read diffusion model: " + config.model_path);
    }
    loader.process_model_files();

    SDVersion version;
    UNetConfig unet_config;
    if (!detect_unet_config(loader, version, unet_config)) {
        return fail("the provided model is not a supported UNet diffusion model");
    }

    for (const CacheSample& sample : samples) {
        if (sample.cond_shape[0] != (int64_t) unet_config.context_dim) {
            return fail("cached text conditioning has an unexpected hidden size; did the cache come from a different model?");
        }
        if (sample.latent_shape[2] != (int64_t) unet_config.in_channels) {
            return fail("cached latents have an unexpected channel count; did the cache come from a different model?");
        }
    }

    constexpr size_t kMaxGraphNodes = 327680;
    ggml_context* params_ctx        = nullptr;
    {
        ggml_init_params ip = {
            /*.mem_size   =*/ 256ull * 1024ull * 1024ull,
            /*.mem_buffer =*/ nullptr,
            /*.no_alloc   =*/ true,
        };
        params_ctx = ggml_init(ip);
        if (params_ctx == nullptr) {
            return fail("failed to allocate the training parameter context");
        }
    }

    auto unet = std::make_unique<UnetModelBlock>(unet_config);
    unet->init(params_ctx, loader.get_tensor_storage_map(), "model.diffusion_model");

    std::map<std::string, ggml_tensor*> param_map;
    unet->get_param_tensors(param_map, "model.diffusion_model");

    auto adapter     = std::make_shared<TrainableLoraAdapter>();
    std::mt19937 rng(config.seed);
    for (const auto& [name, tensor] : param_map) {
        if (name_matches_target(name, config.target_modules)) {
            create_lora_for_param(params_ctx, name, tensor, config.lora_rank, config.lora_alpha, *adapter, rng);
        }
    }
    if (adapter->entries.empty()) {
        return fail("no trainable modules matched --target-modules");
    }

    ggml_backend_t backend = ggml_backend_cpu_init();
    if (backend == nullptr) {
        return fail("failed to initialize the CPU backend");
    }

    ggml_backend_buffer_t params_buffer = ggml_backend_alloc_ctx_tensors(params_ctx, backend);
    if (params_buffer == nullptr) {
        ggml_backend_free(backend);
        return fail("failed to allocate model parameters");
    }

    if (!loader.load_tensors(param_map)) {
        ggml_backend_buffer_free(params_buffer);
        ggml_backend_free(backend);
        return fail("failed to load model weights");
    }

    // Upload the initial LoRA weights.
    for (auto& [name, pair] : adapter->entries) {
        const int64_t fan_in = ggml_n_dims(pair.down) == 2
                                   ? pair.down->ne[0]
                                   : pair.down->ne[0] * pair.down->ne[1] * pair.down->ne[2];
        const float bound = 1.0f / std::sqrt((float) std::max<int64_t>(fan_in, 1));
        std::uniform_real_distribution<float> dist(-bound, bound);
        std::vector<float> down_data(ggml_nelements(pair.down));
        for (float& v : down_data) v = dist(rng);
        std::vector<float> up_data(ggml_nelements(pair.up), 0.0f);
        ggml_backend_tensor_set(pair.down, down_data.data(), 0, down_data.size() * sizeof(float));
        ggml_backend_tensor_set(pair.up, up_data.data(), 0, up_data.size() * sizeof(float));
    }

    // ---- Backend scheduler -------------------------------------------------
    ggml_backend_t backends[1]                = { backend };
    ggml_backend_buffer_type_t bufts[1]       = { ggml_backend_cpu_buffer_type() };
    ggml_backend_sched_t sched = ggml_backend_sched_new(backends, bufts, 1, kMaxGraphNodes, false, true);
    if (sched == nullptr) {
        ggml_backend_buffer_free(params_buffer);
        ggml_backend_free(backend);
        return fail("failed to create the training scheduler");
    }

    const int64_t latent_channels = (int64_t) unet_config.in_channels;

    std::unordered_map<ggml_tensor*, AdamState> adam_states;
    for (ggml_tensor* param : adapter->params) {
        AdamState state;
        state.m.assign((size_t) ggml_nelements(param), 0.0f);
        state.v.assign((size_t) ggml_nelements(param), 0.0f);
        adam_states.emplace(param, std::move(state));
    }

    // Linear beta schedule / alpha bar table (1000 train timesteps).
    constexpr int kTimesteps = 1000;
    constexpr float kBetaStart = 0.00085f;
    constexpr float kBetaEnd   = 0.012f;
    std::vector<float> alphas_cumprod(kTimesteps, 1.0f);
    {
        float acc = 1.0f;
        for (int t = 0; t < kTimesteps; ++t) {
            const float beta = kBetaStart + (kBetaEnd - kBetaStart) * (float) t / (float) (kTimesteps - 1);
            acc *= (1.0f - beta);
            alphas_cumprod[t] = acc;
        }
    }

    std::uniform_int_distribution<int> time_dist(0, kTimesteps - 1);
    std::normal_distribution<float> normal_dist(0.0f, 1.0f);
    std::vector<int> order(samples.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int) i;

    const auto start_time = std::chrono::steady_clock::now();
    float last_loss       = 0.0f;
    float last_snr_weight = 1.0f;
    int steps_completed   = 0;

    const auto save_checkpoint = [&](int step) -> bool {
        const fs::path out_dir  = fs::u8path(config.output_dir.empty() ? config.dataset_dir : config.output_dir);
        std::error_code ec;
        fs::create_directories(out_dir, ec);
        const std::string file_name = config.output_name + (step > 0 ? "_step" + std::to_string(step) : std::string()) + ".safetensors";
        const fs::path out_path     = out_dir / file_name;

        std::vector<std::pair<std::string, std::pair<std::vector<int64_t>, std::vector<float>>>> tensors;
        for (auto& [name, pair] : adapter->entries) {
            for (const char* kind : { "lora_down", "lora_up" }) {
                ggml_tensor* t = std::strcmp(kind, "lora_down") == 0 ? pair.down : pair.up;
                std::vector<float> data((size_t) ggml_nelements(t));
                ggml_backend_tensor_get(t, data.data(), 0, data.size() * sizeof(float));
                const int nd = ggml_n_dims(t);
                std::vector<int64_t> shape;
                for (int i = 0; i < nd; ++i) shape.push_back(t->ne[i]);
                tensors.push_back({ name + "." + kind, { shape, std::move(data) } });
            }
            tensors.push_back({ name + ".alpha",
                                { { 1 }, { (float) config.lora_alpha } } });
        }
        std::string write_error;
        if (!write_safetensors_lora(out_path.string(), tensors, &write_error)) {
            LOG_ERROR("[train] %s", write_error.c_str());
            return false;
        }
        result.final_checkpoint = out_path.string();
        if (config.compress_checkpoint) {
            std::string compress_error;
            if (!lumina_compress_file(out_path.string(), out_path.string() + ".lumina", config.lumina_level, &compress_error)) {
                LOG_WARN("[train] failed to compress checkpoint: %s", compress_error.c_str());
            }
        }
        LOG_INFO("[train] saved checkpoint %s", out_path.string().c_str());
        return true;
    };

    TrainingProgress progress;
    progress.total_steps = config.max_steps;
    progress.phase       = "training";
    if (callback && !callback(progress)) {
        ggml_backend_sched_free(sched);
        ggml_backend_buffer_free(params_buffer);
        ggml_backend_free(backend);
        ggml_free(params_ctx);
        result.error = "cancelled";
        return result;
    }

    for (int step = 1; step <= config.max_steps; ++step) {
        if (config.shuffle) {
            std::shuffle(order.begin(), order.end(), rng);
        }

        for (int accum = 0; accum < std::max(1, config.gradient_accumulation); ++accum) {
            const CacheSample& sample = samples[order[(step * std::max(1, config.gradient_accumulation) + accum) % order.size()]];

            // Sample the timestep and build the noisy latent before the graph is
            // constructed, so the min-SNR loss weight (a build-time constant) can
            // be folded into the loss. Drawing the noise before the timestep keeps
            // the RNG sequence identical to the previous implementation whenever
            // both high-res aids are disabled.
            std::vector<float> noise_data(sample.latent.size());
            for (float& v : noise_data) v = normal_dist(rng);
            if (offset_noise > 0.0f) {
                const int64_t spatial = sample.latent_shape[0] * sample.latent_shape[1];
                for (int64_t c = 0; c < sample.latent_shape[2]; ++c) {
                    const float channel_offset = offset_noise * normal_dist(rng);
                    float* channel             = noise_data.data() + c * spatial;
                    for (int64_t i = 0; i < spatial; ++i) channel[i] += channel_offset;
                }
            }
            const int t_index     = time_dist(rng);
            const float alpha_bar = alphas_cumprod[t_index];
            const float sqrt_ab   = std::sqrt(alpha_bar);
            const float sqrt_1mab = std::sqrt(1.0f - alpha_bar);
            std::vector<float> x_t(sample.latent.size());
            for (size_t i = 0; i < x_t.size(); ++i) {
                x_t[i] = sqrt_ab * sample.latent[i] + sqrt_1mab * noise_data[i];
            }
            float snr_weight = 1.0f;
            if (min_snr_gamma > 0.0f) {
                const float snr = alpha_bar / std::max(1.0f - alpha_bar, 1e-8f);
                snr_weight      = std::min(snr, min_snr_gamma) / snr;
            }
            last_snr_weight = snr_weight;

            // Fresh metadata context + graph per step (backward graphs are not reusable here).
            ggml_init_params ip = {
                /*.mem_size   =*/ 256ull * 1024ull * 1024ull,
                /*.mem_buffer =*/ nullptr,
                /*.no_alloc   =*/ true,
            };
            ggml_context* compute_ctx = ggml_init(ip);
            if (compute_ctx == nullptr) {
                continue;
            }
            ggml_cgraph* graph = ggml_new_graph_custom(compute_ctx, kMaxGraphNodes, true);

            const int64_t lw = sample.latent_shape[0];
            const int64_t lh = sample.latent_shape[1];
            const int64_t lc = sample.latent_shape[2];

            ggml_tensor* x = ggml_new_tensor_4d(compute_ctx, GGML_TYPE_F32, lw, lh, lc, 1);
            ggml_set_input(x);
            ggml_set_name(x, "latent");

            ggml_tensor* noise = ggml_new_tensor_4d(compute_ctx, GGML_TYPE_F32, lw, lh, lc, 1);
            ggml_set_input(noise);
            ggml_set_name(noise, "noise");

            ggml_tensor* timesteps = ggml_new_tensor_1d(compute_ctx, GGML_TYPE_F32, 1);
            ggml_set_input(timesteps);
            ggml_set_name(timesteps, "timesteps");

            const int64_t cond_dim    = sample.cond_shape[0];
            const int64_t cond_tokens = sample.cond_shape[1];
            ggml_tensor* context = ggml_new_tensor_3d(compute_ctx, GGML_TYPE_F32, cond_dim, cond_tokens, 1);
            ggml_set_input(context);
            ggml_set_name(context, "context");

            ggml_tensor* y = nullptr;
            if (unet_config.adm_in_channels > 0 && sd_version_is_sdxl(version)) {
                y = ggml_new_tensor_2d(compute_ctx, GGML_TYPE_F32, unet_config.adm_in_channels, 1);
                ggml_set_input(y);
            }

            GGMLRunnerContext runner_ctx;
            runner_ctx.backend        = backend;
            runner_ctx.ggml_ctx       = compute_ctx;
            runner_ctx.graph          = graph;
            runner_ctx.weight_adapter = adapter;
            runner_ctx.training       = true;

            ggml_tensor* out = unet->forward(&runner_ctx, x, timesteps, context, nullptr, y, 1, {}, 0.0f);

            ggml_tensor* diff = ggml_sub(compute_ctx, out, noise);
            ggml_tensor* sqr  = ggml_sqr(compute_ctx, diff);
            ggml_tensor* loss = ggml_sum(compute_ctx, sqr);
            loss              = ggml_scale(compute_ctx, loss, snr_weight / (float) ggml_nelements(out));
            ggml_set_loss(loss);
            ggml_set_name(loss, "loss");

            ggml_build_forward_expand(graph, loss);
            ggml_build_backward_expand(compute_ctx, graph, nullptr);

            ggml_backend_sched_reset(sched);
            if (!ggml_backend_sched_alloc_graph(sched, graph)) {
                ggml_backend_sched_reset(sched);
                ggml_free(compute_ctx);
                continue;
            }

            // Fill inputs.
            ggml_backend_tensor_set(x, x_t.data(), 0, x_t.size() * sizeof(float));
            ggml_backend_tensor_set(noise, noise_data.data(), 0, noise_data.size() * sizeof(float));

            const float t_value = (float) t_index;
            ggml_backend_tensor_set(timesteps, &t_value, 0, sizeof(float));
            ggml_backend_tensor_set(context, sample.cond.data(), 0, sample.cond.size() * sizeof(float));
            if (y != nullptr) {
                std::vector<float> y_data((size_t) ggml_nelements(y), 0.0f);
                ggml_backend_tensor_set(y, y_data.data(), 0, y_data.size() * sizeof(float));
            }

            if (ggml_backend_sched_graph_compute(sched, graph) != GGML_STATUS_SUCCESS) {
                ggml_backend_sched_reset(sched);
                ggml_free(compute_ctx);
                continue;
            }

            float loss_value = 0.0f;
            ggml_backend_tensor_get(loss, &loss_value, 0, sizeof(float));
            last_loss = loss_value;

            const float accum_scale = 1.0f / (float) std::max(1, config.gradient_accumulation);

            // Gradient clipping.
            double grad_sq = 0.0;
            for (ggml_tensor* param : adapter->params) {
                ggml_tensor* grad = ggml_graph_get_grad(graph, param);
                if (grad == nullptr) continue;
                std::vector<float> g((size_t) ggml_nelements(param));
                ggml_backend_tensor_get(grad, g.data(), 0, g.size() * sizeof(float));
                for (float v : g) grad_sq += (double) v * v;
            }
            float clip_scale = 1.0f;
            const double grad_norm = std::sqrt(grad_sq);
            if (config.max_grad_norm > 0.0f && grad_norm > config.max_grad_norm) {
                clip_scale = (float) (config.max_grad_norm / (grad_norm + 1e-6));
            }

            for (ggml_tensor* param : adapter->params) {
                ggml_tensor* grad = ggml_graph_get_grad(graph, param);
                if (grad == nullptr) continue;
                const size_t n = (size_t) ggml_nelements(param);
                std::vector<float> p(n);
                std::vector<float> g(n);
                ggml_backend_tensor_get(param, p.data(), 0, n * sizeof(float));
                ggml_backend_tensor_get(grad, g.data(), 0, n * sizeof(float));
                for (size_t i = 0; i < n; ++i) g[i] *= accum_scale * clip_scale;
                AdamState& state = adam_states[param];
                const int iteration = step * std::max(1, config.gradient_accumulation) + accum;
                const float bc1   = 1.0f - std::pow(config.adam_beta1, (float) iteration);
                const float bc2   = 1.0f - std::pow(config.adam_beta2, (float) iteration);
                host_adamw(p.data(), g.data(), state, n, config.learning_rate, config.adam_beta1,
                           config.adam_beta2, config.adam_eps, config.weight_decay, bc1, bc2);
                ggml_backend_tensor_set(param, p.data(), 0, n * sizeof(float));
            }

            ggml_backend_sched_reset(sched);
            ggml_free(compute_ctx);
        }

        steps_completed = step;
        if (step % std::max(1, config.log_every_steps) == 0 || step == config.max_steps) {
            const auto now     = std::chrono::steady_clock::now();
            const double secs  = std::chrono::duration<double>(now - start_time).count();
            progress.step      = step;
            progress.loss      = last_loss;
            progress.learning_rate = config.learning_rate;
            progress.steps_per_second = secs > 0 ? step / secs : 0.0;
            LOG_INFO("[train] step %d/%d loss=%.5f snr_w=%.3f %.2f step/s",
                     step, config.max_steps, last_loss, last_snr_weight, progress.steps_per_second);
            if (callback && !callback(progress)) {
                result.error = "cancelled";
                break;
            }
        }
        if (config.save_every_steps > 0 && step % config.save_every_steps == 0) {
            progress.phase = "saving";
            if (callback) callback(progress);
            save_checkpoint(step);
            progress.phase = "training";
        }
    }

    if (result.error != "cancelled") {
        save_checkpoint(0);
        result.ok            = true;
        result.steps_completed = steps_completed;
        result.last_loss       = last_loss;
    }

    progress.phase = "done";
    progress.step  = steps_completed;
    progress.loss  = last_loss;
    if (callback) callback(progress);

    ggml_set_inplace_enabled(true);

    ggml_backend_sched_free(sched);
    ggml_backend_buffer_free(params_buffer);
    ggml_backend_free(backend);
    ggml_free(params_ctx);

    // Optionally bake the freshly trained adapter into the frozen base and write
    // a standalone model. Run only after the training resources are released so
    // the convert pipeline starts from a clean state.
    if (result.ok && config.merge_with_base && !result.final_checkpoint.empty()) {
        progress.phase = "merging";
        if (callback) callback(progress);
        const fs::path out_dir = fs::u8path(config.output_dir.empty() ? config.dataset_dir : config.output_dir);
        std::string merged_name = config.merged_output_name.empty() ? std::string("lumina_merged")
                                                                   : config.merged_output_name;
        std::string model_lower = config.model_path;
        std::transform(model_lower.begin(), model_lower.end(), model_lower.begin(),
                       [](unsigned char c) { return (char) std::tolower(c); });
        const std::string default_ext = model_lower.find(".gguf") != std::string::npos ? ".gguf" : ".safetensors";
        if (!fs::path(merged_name).has_extension()) merged_name += default_ext;
        const std::string merged_path = (out_dir / fs::u8path(merged_name)).string();
        sd_lora_t lora{};
        lora.is_high_noise = false;
        lora.multiplier    = 1.0f;
        lora.path          = result.final_checkpoint.c_str();
        const bool merged_ok = convert_with_components(
            config.model_path.c_str(), nullptr, nullptr, nullptr, nullptr,
            config.vae_path.empty() ? nullptr : config.vae_path.c_str(),
            merged_path.c_str(), SD_TYPE_COUNT, nullptr, false, n_threads, &lora, 1);
        if (merged_ok) {
            result.merged_model = merged_path;
            if (config.compress_checkpoint) {
                std::string compress_error;
                if (!lumina_compress_file(merged_path, merged_path + ".lumina", config.lumina_level, &compress_error)) {
                    LOG_WARN("[train] failed to compress merged model: %s", compress_error.c_str());
                }
            }
            LOG_INFO("[train] saved merged model %s", merged_path.c_str());
        } else {
            LOG_WARN("[train] failed to merge adapter into base model %s", config.model_path.c_str());
        }
        progress.phase = "done";
        if (callback) callback(progress);
    }

    // When only the merged model is wanted, drop the adapter afterwards. It is
    // kept on failure so a long run is never wasted.
    if (result.ok && !config.export_adapter && !result.final_checkpoint.empty() &&
        (!config.merge_with_base || !result.merged_model.empty())) {
        std::error_code remove_ec;
        fs::remove(fs::u8path(result.final_checkpoint), remove_ec);
        fs::remove(fs::u8path(result.final_checkpoint + ".lumina"), remove_ec);
        result.final_checkpoint.clear();
    }
    return result;
}

}  // namespace lumina
