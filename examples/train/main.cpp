// Lumina-Artist LoRA training / dataset preprocessing command line tool.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "common/log.h"
#include "common/media_io.h"
#include "stable-diffusion.h"
#include "training/training.h"

#include "preprocess.h"

#ifdef LUMINA_TRAIN_GUI
#include "gui.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#endif

namespace fs = std::filesystem;

namespace {

void print_usage() {
    printf("Lumina Artist Train\n\n");
    printf("usage:\n");
    printf("  Lumina-Artist-Train preprocess --model <model> [--vae <vae>] --dataset <dir> [--resolution 512]\n");
    printf("                          [--caption-ext .txt] [--threads N] [--step 64] [--no-bucketing]\n");
    printf("  Lumina-Artist-Train train      --model <model> --dataset <dir> [--config <config.ini>] [--output <dir>]\n");
    printf("                          [--resolution 512] [--no-bucketing] [--precision fp32|fp16|int8|int4]\n");
    printf("                          [--rank 16] [--alpha 16] [--lr 1e-4]\n");
    printf("                          [--steps 2000] [--batch 1] [--accum 1] [--threads N] [--seed 42]\n");
    printf("                          [--save-every 500] [--log-every 10] [--no-compress] [--lumina-level 6]\n");
    printf("                          [--target-modules to_q,to_k,to_v,to_out.0]\n");
    printf("                          [--offset-noise 0.0] [--min-snr-gamma 0.0] [--highres-fix]\n");
    printf("                          [--export-adapter|--no-export-adapter]\n");
    printf("                          [--merge] [--merged-name lumina_merged]   merge adapter into the base model\n");
    printf("  Lumina-Artist-Train config-export <config.ini> [same overrides as train]\n");
    printf("  Lumina-Artist-Train config-import <config.ini>\n");
    printf("  Lumina-Artist-Train merge      --model <base> --adapter <lora>[:weight]... [--output out.safetensors]\n");
    printf("                          [--type f16] [--compress] [--lumina-level 6]\n");
    printf("  Lumina-Artist-Train compress   <input> [output.lumina] [level]\n");
    printf("  Lumina-Artist-Train scan       <dataset-dir> [--caption-ext .txt]\n");
    printf("  Lumina-Artist-Train --self-test   render the UI headlessly and exit\n");
}

bool arg_value(int argc, char** argv, const char* name, std::string& out) {
    for (int i = 0; i < argc - 1; ++i) {
        if (std::strcmp(argv[i], name) == 0) {
            out = argv[i + 1];
            return true;
        }
    }
    return false;
}

bool arg_flag(int argc, char** argv, const char* name) {
    for (int i = 0; i < argc; ++i) {
        if (std::strcmp(argv[i], name) == 0) {
            return true;
        }
    }
    return false;
}

int arg_int(int argc, char** argv, const char* name, int fallback) {
    std::string v;
    if (arg_value(argc, argv, name, v)) {
        return std::atoi(v.c_str());
    }
    return fallback;
}

float arg_float(int argc, char** argv, const char* name, float fallback) {
    std::string v;
    if (arg_value(argc, argv, name, v)) {
        return std::strtof(v.c_str(), nullptr);
    }
    return fallback;
}

// Parse `path` or `path:weight`; a bare Windows drive letter is not a weight.
void split_adapter_spec(const std::string& spec, std::string& path, float& weight) {
    path   = spec;
    weight = 1.0f;
    const size_t pos = spec.find_last_of(':');
    if (pos == std::string::npos || pos == 0) return;
    if (pos == 1 && pos + 1 < spec.size() && (spec[2] == '\\' || spec[2] == '/')) return;
    const std::string tail = spec.substr(pos + 1);
    if (tail.empty()) return;
    char* end = nullptr;
    const float parsed = std::strtof(tail.c_str(), &end);
    if (end == nullptr || *end != '\0') return;
    path   = spec.substr(0, pos);
    weight = parsed;
}

std::vector<std::string> split_commas(const std::string& value) {
    std::vector<std::string> out;
    std::string current;
    for (char c : value) {
        if (c == ',') {
            if (!current.empty()) out.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}


int cmd_preprocess(int argc, char** argv) {
    lumina::TrainingConfig config;
    if (!arg_value(argc, argv, "--model", config.model_path) ||
        !arg_value(argc, argv, "--dataset", config.dataset_dir)) {
        fprintf(stderr, "preprocess: --model and --dataset are required\n");
        return 1;
    }
    arg_value(argc, argv, "--vae", config.vae_path);
    arg_value(argc, argv, "--caption-ext", config.caption_extension);
    config.resolution  = arg_int(argc, argv, "--resolution", 512);
    config.bucket_step = arg_int(argc, argv, "--step", 64);
    config.num_threads = arg_int(argc, argv, "--threads", 0);
    config.enable_bucketing = !arg_flag(argc, argv, "--no-bucketing");

    lumina::PreprocessResult result = lumina::preprocess_dataset(
        config, [](const lumina::PreprocessProgress& progress) {
            printf("[preprocess] %d/%d %s\n", progress.done, progress.total, progress.image_path.c_str());
            return true;
        });
    if (!result.ok) {
        fprintf(stderr, "preprocess: %s\n", result.error.c_str());
        return 1;
    }
    printf("preprocess: wrote %d/%d samples\n", result.processed, result.total);
    return 0;
}

// Applies command-line overrides on top of `config` (which may already have
// been populated from a config file).
void apply_train_overrides(int argc, char** argv, lumina::TrainingConfig& config) {
    std::string model, dataset, output, precision, targets;
    if (arg_value(argc, argv, "--model", model)) config.model_path = model;
    if (arg_value(argc, argv, "--dataset", dataset)) config.dataset_dir = dataset;
    if (arg_value(argc, argv, "--output", output)) config.output_dir = output;
    if (arg_value(argc, argv, "--precision", precision)) {
        lumina::train_precision_from_string(precision, config.precision);
    }
    config.lora_rank   = arg_int(argc, argv, "--rank", config.lora_rank);
    config.lora_alpha  = arg_float(argc, argv, "--alpha", config.lora_alpha);
    config.learning_rate = arg_float(argc, argv, "--lr", config.learning_rate);
    config.max_steps   = arg_int(argc, argv, "--steps", config.max_steps);
    config.batch_size  = arg_int(argc, argv, "--batch", config.batch_size);
    config.gradient_accumulation = arg_int(argc, argv, "--accum", config.gradient_accumulation);
    config.resolution  = arg_int(argc, argv, "--resolution", config.resolution);
    config.seed        = arg_int(argc, argv, "--seed", config.seed);
    config.num_threads = arg_int(argc, argv, "--threads", config.num_threads);
    config.save_every_steps = arg_int(argc, argv, "--save-every", config.save_every_steps);
    config.log_every_steps  = arg_int(argc, argv, "--log-every", config.log_every_steps);
    config.lumina_level     = arg_int(argc, argv, "--lumina-level", config.lumina_level);
    config.compress_checkpoint = !arg_flag(argc, argv, "--no-compress");
    {
        std::string offset_str, min_snr_str;
        const bool has_offset  = arg_value(argc, argv, "--offset-noise", offset_str);
        const bool has_min_snr = arg_value(argc, argv, "--min-snr-gamma", min_snr_str);
        if (has_offset)  config.offset_noise  = std::strtof(offset_str.c_str(), nullptr);
        if (has_min_snr) config.min_snr_gamma = std::strtof(min_snr_str.c_str(), nullptr);
        // Convenience preset for training above SD1.x's native 512px.
        if (arg_flag(argc, argv, "--highres-fix")) {
            if (!has_offset)  config.offset_noise  = 0.1f;
            if (!has_min_snr) config.min_snr_gamma = 5.0f;
        }
    }
    if (arg_value(argc, argv, "--target-modules", targets)) {
        config.target_modules = split_commas(targets);
    }
    if (arg_flag(argc, argv, "--no-bucketing")) config.enable_bucketing = false;
    if (arg_flag(argc, argv, "--bucketing")) config.enable_bucketing = true;
    if (arg_flag(argc, argv, "--no-export-adapter")) config.export_adapter = false;
    if (arg_flag(argc, argv, "--export-adapter")) config.export_adapter = true;
    if (arg_flag(argc, argv, "--merge") || arg_flag(argc, argv, "--merge-with-base")) config.merge_with_base = true;
    std::string merged_name;
    if (arg_value(argc, argv, "--merged-name", merged_name)) config.merged_output_name = merged_name;
}

int cmd_config_export(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "config-export: <config.ini>\n");
        return 1;
    }
    lumina::TrainingConfig config;
    std::string base;
    if (arg_value(argc, argv, "--config", base)) {
        std::string error;
        if (!lumina::load_training_config(base, config, &error)) {
            fprintf(stderr, "config-export: %s\n", error.c_str());
            return 1;
        }
    }
    apply_train_overrides(argc, argv, config);
    std::string error;
    if (!lumina::save_training_config(config, argv[2], &error)) {
        fprintf(stderr, "config-export: %s\n", error.c_str());
        return 1;
    }
    printf("wrote training config %s\n", argv[2]);
    return 0;
}

int cmd_config_import(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "config-import: <config.ini>\n");
        return 1;
    }
    lumina::TrainingConfig config;
    std::string error;
    if (!lumina::load_training_config(argv[2], config, &error)) {
        fprintf(stderr, "config-import: %s\n", error.c_str());
        return 1;
    }
    printf("model            : %s\n", config.model_path.c_str());
    printf("dataset          : %s\n", config.dataset_dir.c_str());
    printf("output           : %s\n", config.output_dir.c_str());
    printf("precision        : %s\n", lumina::train_precision_name(config.precision));
    printf("resolution       : %d\n", config.resolution);
    printf("lora rank/alpha  : %d / %.1f\n", config.lora_rank, config.lora_alpha);
    printf("steps            : %d\n", config.max_steps);
    printf("learning rate    : %.6g\n", config.learning_rate);
    printf("offset noise     : %.3f\n", config.offset_noise);
    printf("min-SNR gamma    : %.3f\n", config.min_snr_gamma);
    printf("bucketing        : %s\n", config.enable_bucketing ? "true" : "false");
    printf("batch / accum    : %d / %d\n", config.batch_size, config.gradient_accumulation);
    printf("threads          : %d\n", config.num_threads);
    printf("save every       : %d\n", config.save_every_steps);
    printf("export adapter   : %s\n", config.export_adapter ? "true" : "false");
    printf("merge with base  : %s\n", config.merge_with_base ? "true" : "false");
    if (config.merge_with_base) printf("merged name      : %s\n", config.merged_output_name.c_str());
    return 0;
}

int cmd_train(int argc, char** argv) {
    lumina::TrainingConfig config;
    std::string config_file;
    if (arg_value(argc, argv, "--config", config_file)) {
        std::string error;
        if (!lumina::load_training_config(config_file, config, &error)) {
            fprintf(stderr, "train: %s\n", error.c_str());
            return 1;
        }
    }
    apply_train_overrides(argc, argv, config);
    if (config.model_path.empty() || config.dataset_dir.empty()) {
        fprintf(stderr, "train: --model and --dataset are required (or provide --config)\n");
        return 1;
    }

    printf("Lumina Artist Train LoRA training\n");
    printf("  model     : %s\n", config.model_path.c_str());
    printf("  dataset   : %s\n", config.dataset_dir.c_str());
    printf("  precision : %s\n", lumina::train_precision_name(config.precision));
    printf("  rank/alpha: %d / %.1f\n", config.lora_rank, config.lora_alpha);
    printf("  hires aids: offset_noise=%.3f min_snr_gamma=%.3f\n", config.offset_noise, config.min_snr_gamma);
    printf("  steps     : %d\n", config.max_steps);
    printf("  threads   : %d\n", config.num_threads);
    printf("  export    : adapter=%s merge=%s\n",
           config.export_adapter ? "yes" : "no", config.merge_with_base ? "yes" : "no");

    lumina::TrainingResult result = lumina::train_lora(config, [](const lumina::TrainingProgress& progress) {
        return true;
    });
    if (!result.ok) {
        fprintf(stderr, "training failed: %s\n", result.error.c_str());
        return 1;
    }
    printf("training done: %d steps, last loss %.5f\n", result.steps_completed, result.last_loss);
    if (!result.final_checkpoint.empty()) {
        printf("adapter: %s\n", result.final_checkpoint.c_str());
    }
    if (!result.merged_model.empty()) {
        printf("merged model: %s\n", result.merged_model.c_str());
    }
    return 0;
}

int cmd_compress(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "compress: <input> [output.lumina] [level]\n");
        return 1;
    }
    const std::string input  = argv[2];
    const std::string output = argc >= 4 ? argv[3] : input + ".lumina";
    const int level          = argc >= 5 ? std::atoi(argv[4]) : 6;
    char error[512] = { 0 };
    if (!sd_lumina_compress(input.c_str(), output.c_str(), level, error, sizeof(error))) {
        fprintf(stderr, "compress failed: %s\n", error);
        return 1;
    }
    printf("compressed %s -> %s\n", input.c_str(), output.c_str());
    return 0;
}

// Merge one or more trained adapters into a base checkpoint, writing a new
// standalone model. Equivalent to the trainer's `--merge` export, but usable
// on any adapter without retraining.
int cmd_merge(int argc, char** argv) {
    std::string model, output, type_str;
    if (!arg_value(argc, argv, "--model", model)) {
        fprintf(stderr, "merge: --model <base> is required\n");
        return 1;
    }
    std::vector<std::string> adapter_specs;
    for (int i = 0; i < argc - 1; ++i) {
        if (std::strcmp(argv[i], "--adapter") == 0) adapter_specs.push_back(argv[i + 1]);
    }
    if (adapter_specs.empty()) {
        fprintf(stderr, "merge: at least one --adapter <path>[:weight] is required\n");
        return 1;
    }
    arg_value(argc, argv, "--output", output);
    arg_value(argc, argv, "--type", type_str);
    // Block-quantized weights are not a safetensors dtype, so a `.gguf` base
    // defaults to a `.gguf` output; a `.safetensors` output would need an
    // explicit `--type f16` to dequantize.
    std::string model_lower = model;
    std::transform(model_lower.begin(), model_lower.end(), model_lower.begin(),
                   [](unsigned char c) { return (char) std::tolower(c); });
    const std::string default_ext = model_lower.find(".gguf") != std::string::npos ? ".gguf" : ".safetensors";
    if (output.empty()) {
        output = fs::path(model).replace_extension().string() + "_merged" + default_ext;
    }
    if (!fs::path(output).has_extension()) output += default_ext;

    std::vector<std::string> paths;
    std::vector<sd_lora_t> loras;
    paths.reserve(adapter_specs.size());
    for (const auto& spec : adapter_specs) {
        std::string path;
        float weight = 1.0f;
        split_adapter_spec(spec, path, weight);
        paths.push_back(path);
        loras.push_back({ false, weight, paths.back().c_str() });
    }
    sd_type_t output_type = SD_TYPE_COUNT;
    if (!type_str.empty()) {
        output_type = str_to_sd_type(type_str.c_str());
        if (output_type == SD_TYPE_COUNT) {
            fprintf(stderr, "merge: invalid --type '%s'\n", type_str.c_str());
            return 1;
        }
    }
    const int threads = arg_int(argc, argv, "--threads", 0);
    printf("merge: base=%s adapters=%zu -> %s\n", model.c_str(), loras.size(), output.c_str());
    if (!convert_with_components(model.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, output.c_str(),
                                output_type, nullptr, false, threads, loras.data(), (int) loras.size())) {
        fprintf(stderr, "merge failed\n");
        return 1;
    }
    printf("merged model: %s\n", output.c_str());
    if (arg_flag(argc, argv, "--compress")) {
        const int level = arg_int(argc, argv, "--lumina-level", 6);
        char error[512] = { 0 };
        const std::string lumina = output + ".lumina";
        if (sd_lumina_compress(output.c_str(), lumina.c_str(), level, error, sizeof(error))) {
            printf("lumina: %s\n", lumina.c_str());
        } else {
            fprintf(stderr, "compress failed: %s\n", error);
        }
    }
    return 0;
}

int cmd_scan(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "scan: <dataset-dir> [--caption-ext .txt]\n");
        return 1;
    }
    std::string caption_ext = ".txt";
    arg_value(argc, argv, "--caption-ext", caption_ext);
    std::string error;
    auto samples = lumina::scan_dataset(argv[2], caption_ext, &error);
    if (samples.empty()) {
        fprintf(stderr, "scan: %s\n", error.c_str());
        return 1;
    }
    for (const auto& sample : samples) {
        printf("%s  %dx%d  caption=\"%s\"\n", sample.image_path.c_str(), sample.width, sample.height, sample.caption.c_str());
    }
    printf("scan: %zu samples\n", samples.size());
    return 0;
}

// Route the core library's log messages (including the `[train]` progress
// lines) through the example logger so the training CLI is not silent.
void train_log_cb(enum sd_log_level_t level, const char* log, void*) {
    log_print(level, log, log_level, log_color);
}

}  // namespace

int main(int argc, char** argv) {
    sd_set_log_callback(train_log_cb, nullptr);
#ifdef LUMINA_TRAIN_GUI
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--self-test") == 0 || std::strcmp(argv[i], "self-test") == 0) {
            return lumina::run_training_self_test(true);
        }
    }
    if (argc < 2) {
        if (HWND console = GetConsoleWindow()) {
            ShowWindow(console, SW_HIDE);
        }
        return lumina::run_training_gui();
    }
#else
    if (argc < 2) {
        print_usage();
        return 0;
    }
#endif
    const std::string command = argv[1];
    if (command == "preprocess") {
        return cmd_preprocess(argc, argv);
    }
    if (command == "train") {
        return cmd_train(argc, argv);
    }
    if (command == "config-export") {
        return cmd_config_export(argc, argv);
    }
    if (command == "config-import") {
        return cmd_config_import(argc, argv);
    }
    if (command == "merge") {
        return cmd_merge(argc, argv);
    }
    if (command == "compress") {
        return cmd_compress(argc, argv);
    }
    if (command == "scan") {
        return cmd_scan(argc, argv);
    }
    if (command == "--help" || command == "-h" || command == "help") {
        print_usage();
        return 0;
    }
    fprintf(stderr, "unknown command '%s'\n", command.c_str());
    print_usage();
    return 1;
}
