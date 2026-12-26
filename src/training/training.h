#ifndef __LUMINA_TRAINING_H__
#define __LUMINA_TRAINING_H__

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "ggml.h"

namespace lumina {

// Numerical precision used for the *trainable* tensors and the compute graph.
// The frozen base model can additionally be stored in a quantized format (see
// `base_weight_type`); INT8 / INT4 select a Q8_0 / Q4_0 base to fit small RAM.
enum class TrainPrecision {
    FP32,
    FP16,
    INT8,
    INT4,
};

const char* train_precision_name(TrainPrecision precision);
bool train_precision_from_string(const std::string& value, TrainPrecision& out);

// Format used to persist the frozen base UNet weights while training. The
// trainable LoRA tensors always use `train_precision`.
ggml_type train_base_weight_type(TrainPrecision precision);

// ggml type used for the forward/backward activations and LoRA weights.
ggml_type train_compute_type(TrainPrecision precision);

struct TrainingConfig {
    // model
    std::string model_path;   // diffusion model (UNet) file (.gguf/.safetensors/.lumina)
    std::string vae_path;     // optional external VAE
    std::string output_dir;   // where checkpoints are written
    std::string output_name = "lumina_lora";

    // data
    std::string dataset_dir = "D:\\A-Dataset";
    int resolution          = 512;
    bool enable_bucketing   = true;
    int bucket_step         = 64;
    std::string caption_extension = ".txt";

    // precision
    TrainPrecision precision = TrainPrecision::FP16;

    // LoRA
    int lora_rank                = 16;
    float lora_alpha             = 16.0f;
    std::vector<std::string> target_modules = { "to_q", "to_k", "to_v", "to_out.0", "proj_in", "proj_out", "ff.net.0.proj", "ff.net.2" };

    // High-resolution training aids (0 disables each).
    //
    // `offset_noise` adds a per-channel constant offset to the training noise
    // (Nichol & Dhariwal, "Improved Denoising Diffusion Probabilistic Models").
    // This is the documented fix for the low-frequency / composition collapse
    // that SD1.x shows when sampled above its native 512px resolution: the
    // model is taught to predict noise that carries a per-channel DC bias, so
    // it learns to reproduce large-scale structure instead of only high
    // frequencies. Recommended value for high-res SD1.5 LoRA: 0.1.
    //
    // `min_snr_gamma` weights the per-timestep loss by min(SNR_t, gamma) / SNR_t
    // (Hang et al., "Efficient Diffusion Training via Min-SNR Weighting
    // Strategy"). It keeps the very noisy timesteps from dominating the
    // gradient and stabilizes fine-tuning. Recommended value: 5.0.
    float offset_noise           = 0.0f;
    float min_snr_gamma          = 0.0f;

    // optimization
    int batch_size          = 1;
    int gradient_accumulation = 1;
    int max_steps           = 2000;
    float learning_rate     = 1e-4f;
    float weight_decay      = 0.01f;
    float adam_beta1        = 0.9f;
    float adam_beta2        = 0.999f;
    float adam_eps          = 1e-8f;
    int warmup_steps        = 100;
    float max_grad_norm     = 1.0f;
    int seed                = 42;
    int num_threads         = 0;
    bool shuffle            = true;

    // checkpointing / logging
    int save_every_steps    = 500;
    int log_every_steps     = 10;
    bool compress_checkpoint = true;
    int lumina_level        = 6;

    // Export. `export_adapter` keeps the trained LoRA file(s); `merge_with_base`
    // additionally writes a full base+adapter model next to them.
    bool export_adapter             = true;
    bool merge_with_base            = false;
    std::string merged_output_name  = "lumina_merged";
};

struct TrainingProgress {
    int step              = 0;
    int total_steps       = 0;
    float loss            = 0.0f;
    float learning_rate   = 0.0f;
    double steps_per_second = 0.0;
    std::string phase;  // e.g. "training", "saving", "done"
};

// Serialize / deserialize a training configuration to a simple `key = value`
// text file. The format is stable and human editable; unknown keys are ignored
// on load so files remain forward compatible.
bool save_training_config(const TrainingConfig& config, const std::string& path, std::string* error = nullptr);
bool load_training_config(const std::string& path, TrainingConfig& config, std::string* error = nullptr);

// True when `path` looks like a Lumina-Artist training configuration.
bool is_training_config_path(const std::string& path);

// Callback returning false requests cancellation of the training run.
using TrainingCallback = std::function<bool(const TrainingProgress&)>;

struct TrainingResult {
    bool ok = false;
    std::string error;
    std::string final_checkpoint;
    std::string merged_model;
    int steps_completed = 0;
    float last_loss      = 0.0f;
};

// Run LoRA fine-tuning of the UNet inside `config.model_path` on the image /
// caption dataset in `config.dataset_dir`. This is the C++ entry point used by
// both the training CLI and the desktop application.
TrainingResult train_lora(const TrainingConfig& config, const TrainingCallback& callback);

// Enumerate the image samples a dataset directory would contribute. Useful for
// validating a dataset before launching a long run.
struct DatasetSampleInfo {
    std::string image_path;
    std::string caption;
    int width  = 0;
    int height = 0;
};
std::vector<DatasetSampleInfo> scan_dataset(const std::string& dataset_dir,
                                            const std::string& caption_extension,
                                            std::string* error = nullptr);

}  // namespace lumina

#endif  // __LUMINA_TRAINING_H__
