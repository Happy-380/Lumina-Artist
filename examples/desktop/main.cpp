// Lumina-Artist desktop application (Dear ImGui + Direct3D 11).
//
// Two entry modes:
//   * no command line arguments -> the desktop UI.
//   * arguments present         -> a console CLI (train, generate, compress,
//     config-export, config-import).
//
// `--self-test` renders the UI headlessly (no window) so the interface can be
// checked from scripts and CI.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "common/gui/lumina_gui.h"
#include "common/gui/lumina_i18n.h"
#include "common/gui/lumina_theme.h"
#include "common/media_io.h"
#include "stable-diffusion.h"
#include "training/training.h"

#include "imgui.h"

namespace fs = std::filesystem;

using lumina::gui::Lang;
using lumina::gui::Strings;
using lumina::gui::NavIcon;
using lumina::gui::ThemeMode;
using lumina::gui::accent_button;
using lumina::gui::animate_value;
using lumina::gui::damp;
using lumina::gui::field_label;
using lumina::gui::nav_item;
using lumina::gui::set_field_width;
using lumina::gui::sidebar_width;
using lumina::gui::path_field;
using lumina::gui::tr;
using lumina::gui::ui_scale;

// ===========================================================================
// Shared helpers
// ===========================================================================

namespace {

void copy_to_buffer(char* buffer, size_t size, const std::string& value) {
    if (size == 0) return;
    std::snprintf(buffer, size, "%s", value.c_str());
}

std::string exe_directory() {
    char path[MAX_PATH] = { 0 };
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    return fs::path(path).parent_path().string();
}

// Model directory is always the relative `models/` folder next to the
// executable. The GUI changes its working directory to the executable folder
// at startup, so this resolves to ./models. LUMINA_MODELS_DIR overrides it.
std::string default_models_dir() {
    std::error_code ec;
    const char* env = std::getenv("LUMINA_MODELS_DIR");
    if (env != nullptr && *env != '\0') {
        return std::string(env);
    }
    if (fs::is_directory("models", ec)) {
        return "models";
    }
    const fs::path exe_models = fs::u8path(exe_directory()) / u8"models";
    if (fs::is_directory(exe_models, ec)) {
        return exe_models.string();
    }
    return "models";
}


void use_executable_directory() {
    const std::string dir = exe_directory();
    if (!dir.empty()) {
        SetCurrentDirectoryA(dir.c_str());
    }
}

std::string file_name(const std::string& path) {
    return fs::path(path).filename().string();
}

// Friendly adapter label: strip `.lumina` and the inner model extension so a
// file like `anime-ghibli-lora.safetensors.lumina` shows as `anime-ghibli-lora`.
std::string adapter_display_name(const std::string& path) {
    std::string name = file_name(path);
    for (int pass = 0; pass < 2; ++pass) {
        bool stripped = false;
        for (const char* ext : { ".lumina", ".safetensors", ".gguf", ".ckpt", ".pt", ".pth" }) {
            const size_t len = std::strlen(ext);
            if (name.size() > len && name.compare(name.size() - len, len, ext) == 0) {
                name.erase(name.size() - len);
                stripped = true;
                break;
            }
        }
        if (!stripped) break;
    }
    return name;
}

// Optional per-adapter prompt template / recommended settings, loaded from
// `models/adapters.txt` (tab-separated). Empty fields are ignored.
struct AdapterMeta {
    std::string trigger;  // prompt trigger words to prepend
    int steps = 0;        // 0 = leave the user's value
    float cfg = 0.0f;     // 0 = leave the user's value
    std::string sampler;  // empty = leave the user's value
    std::string note;     // short human-readable description
};

std::map<std::string, AdapterMeta> load_adapter_meta(const std::string& dir) {
    std::map<std::string, AdapterMeta> meta;
    if (dir.empty()) return meta;
    std::error_code ec;
    const fs::path path = fs::u8path(dir) / u8"adapters.txt";
    if (!fs::is_regular_file(path, ec)) return meta;
    std::ifstream f(path, std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> fields;
        std::string cur;
        for (char c : line) {
            if (c == '\t') { fields.push_back(cur); cur.clear(); }
            else cur.push_back(c);
        }
        fields.push_back(cur);
        if (fields.empty() || fields[0].empty()) continue;
        AdapterMeta m;
        if (fields.size() > 1) m.trigger = fields[1];
        if (fields.size() > 2 && !fields[2].empty()) m.steps = std::atoi(fields[2].c_str());
        if (fields.size() > 3 && !fields[3].empty()) m.cfg = std::strtof(fields[3].c_str(), nullptr);
        if (fields.size() > 4) m.sampler = fields[4];
        if (fields.size() > 5) m.note = fields[5];
        meta[fields[0]] = std::move(m);
    }
    return meta;
}

bool has_model_extension(const std::string& path) {
    std::string ext = fs::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return (char) std::tolower(c); });
    return ext == ".gguf" || ext == ".safetensors" || ext == ".lumina" ||
           ext == ".ckpt" || ext == ".pt" || ext == ".pth";
}

std::string to_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return (char) std::tolower(c); });
    return value;
}

bool model_path_is_sdxl(const std::string& path) {
    const std::string name = to_lower(file_name(path));
    return name.find("sdxl") != std::string::npos ||
           name.find("xl") != std::string::npos;
}

// LoRA / VAE / TAESD / ESRGAN files are not diffusion models.
bool is_auxiliary_name(const std::string& path) {
    const std::string name = to_lower(file_name(path));
    static const char* keys[] = { "lora", "lycoris", "taesd", "esrgan", "upscal", "_vae", "vae." };
    for (const char* key : keys) {
        if (name.find(key) != std::string::npos) return true;
    }
    return false;
}

std::vector<std::string> list_model_files(const std::string& dir) {
    std::vector<std::string> models;
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(fs::u8path(dir), ec)) return models;
    for (const auto& entry : fs::directory_iterator(fs::u8path(dir), ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::string path = entry.path().string();
        if (has_model_extension(path) && !is_auxiliary_name(path)) models.push_back(path);
    }
    std::sort(models.begin(), models.end());
    return models;
}

// LoRA / LyCORIS adapter files in a directory (as opposed to base checkpoints).
std::vector<std::string> list_lora_files(const std::string& dir) {
    std::vector<std::string> loras;
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(fs::u8path(dir), ec)) return loras;
    for (const auto& entry : fs::directory_iterator(fs::u8path(dir), ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::string path = entry.path().string();
        if (!has_model_extension(path)) continue;
        const std::string name = to_lower(file_name(path));
        if (name.find("lora") != std::string::npos || name.find("lycoris") != std::string::npos) {
            loras.push_back(path);
        }
    }
    std::sort(loras.begin(), loras.end());
    return loras;
}

// First file whose lowercased name contains all `needles` (and no `exclude`).
std::string find_file_containing(const std::string& dir,
                                 const std::vector<std::string>& needles,
                                 const std::vector<std::string>& exclude = {}) {
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(fs::u8path(dir), ec)) return std::string();
    std::vector<std::string> files;
    for (const auto& entry : fs::directory_iterator(fs::u8path(dir), ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::string path = entry.path().string();
        if (!has_model_extension(path)) continue;
        files.push_back(path);
    }
    std::sort(files.begin(), files.end());
    for (const std::string& path : files) {
        const std::string name = to_lower(file_name(path));
        bool match = true;
        for (const std::string& needle : needles) {
            if (name.find(to_lower(needle)) == std::string::npos) { match = false; break; }
        }
        for (const std::string& bad : exclude) {
            if (name.find(to_lower(bad)) != std::string::npos) { match = false; break; }
        }
        if (match) return path;
    }
    return std::string();
}

int align64(int value) {
    if (value < 64) return 64;
    return std::max(64, (int) std::lround(value / 64.0) * 64);
}

// Apply an aspect-ratio preset while preserving the current pixel count (the
// same idea as the trainer's aspect-ratio bucketing), then round each edge up
// to a multiple of 64 and clamp to the supported range.
void apply_aspect_ratio(int& width, int& height, double rw, double rh) {
    if (rw <= 0.0 || rh <= 0.0 || width <= 0 || height <= 0) {
        return;
    }
    const double area = (double) width * (double) height;
    const int w = (int) std::lround(std::sqrt(area * rw / rh));
    const int h = (int) std::lround(std::sqrt(area * rh / rw));
    width  = std::min(4096, align64(w));
    height = std::min(4096, align64(h));
}

sd_image_t resize_image(const sd_image_t& src, int width, int height) {
    sd_image_t out{};
    out.width   = (uint32_t) width;
    out.height  = (uint32_t) height;
    out.channel = src.channel;
    out.data    = resize_image_uint8(src.data, (int) src.width, (int) src.height,
                                     (int) src.channel, width, height);
    return out;
}

std::string timestamp_name(const char* extension) {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_s(&tm, &t);
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "lumina_%Y%m%d_%H%M%S", &tm);
    return std::string(buffer) + extension;
}

// ===========================================================================
// Console mode
// ===========================================================================

void attach_parent_console() {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* dummy = nullptr;
        freopen_s(&dummy, "CONOUT$", "w", stdout);
        freopen_s(&dummy, "CONOUT$", "w", stderr);
        freopen_s(&dummy, "CONIN$", "r", stdin);
    }
}

bool cli_value(int argc, char** argv, const char* name, std::string& out) {
    for (int i = 0; i < argc - 1; ++i) {
        if (std::strcmp(argv[i], name) == 0) { out = argv[i + 1]; return true; }
    }
    return false;
}

bool cli_flag(int argc, char** argv, const char* name) {
    for (int i = 0; i < argc; ++i) {
        if (std::strcmp(argv[i], name) == 0) return true;
    }
    return false;
}

int cli_int(int argc, char** argv, const char* name, int fallback) {
    std::string v;
    return cli_value(argc, argv, name, v) ? std::atoi(v.c_str()) : fallback;
}

float cli_float(int argc, char** argv, const char* name, float fallback) {
    std::string v;
    return cli_value(argc, argv, name, v) ? std::strtof(v.c_str(), nullptr) : fallback;
}

// Parse an adapter spec of the form `path` or `path:weight`. The weight is only
// accepted when it parses as a number after the last colon, so Windows paths
// such as `D:\models\x.safetensors` are left untouched.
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

std::vector<std::string> cli_split_commas(const std::string& value) {
    std::vector<std::string> out;
    std::string current;
    for (char c : value) {
        if (c == ',') { if (!current.empty()) out.push_back(current); current.clear(); }
        else current.push_back(c);
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

void apply_cli_overrides(int argc, char** argv, lumina::TrainingConfig& config) {
    std::string value;
    if (cli_value(argc, argv, "--model", value)) config.model_path = value;
    if (cli_value(argc, argv, "--dataset", value)) config.dataset_dir = value;
    if (cli_value(argc, argv, "--output", value)) config.output_dir = value;
    if (cli_value(argc, argv, "--precision", value)) lumina::train_precision_from_string(value, config.precision);
    if (cli_value(argc, argv, "--target-modules", value)) config.target_modules = cli_split_commas(value);
    config.lora_rank             = cli_int(argc, argv, "--rank", config.lora_rank);
    config.lora_alpha            = cli_float(argc, argv, "--alpha", config.lora_alpha);
    config.learning_rate         = cli_float(argc, argv, "--lr", config.learning_rate);
    config.max_steps             = cli_int(argc, argv, "--steps", config.max_steps);
    config.batch_size            = cli_int(argc, argv, "--batch", config.batch_size);
    config.gradient_accumulation = cli_int(argc, argv, "--accum", config.gradient_accumulation);
    config.resolution            = cli_int(argc, argv, "--resolution", config.resolution);
    config.seed                  = cli_int(argc, argv, "--seed", config.seed);
    config.num_threads           = cli_int(argc, argv, "--threads", config.num_threads);
    config.save_every_steps      = cli_int(argc, argv, "--save-every", config.save_every_steps);
    config.log_every_steps       = cli_int(argc, argv, "--log-every", config.log_every_steps);
    config.lumina_level          = cli_int(argc, argv, "--lumina-level", config.lumina_level);
    if (cli_flag(argc, argv, "--no-compress")) config.compress_checkpoint = false;
    if (cli_flag(argc, argv, "--no-export-adapter")) config.export_adapter = false;
    if (cli_flag(argc, argv, "--export-adapter")) config.export_adapter = true;
    if (cli_flag(argc, argv, "--merge") || cli_flag(argc, argv, "--merge-with-base")) config.merge_with_base = true;
    if (cli_value(argc, argv, "--merged-name", value)) config.merged_output_name = value;
}

void print_console_usage() {
    printf("Lumina Artist GUI %s\n\n", sd_version());
    printf("With no arguments the desktop UI starts. With arguments this console is used.\n\n");
    printf("  Lumina-Artist-GUI train [--config <file>] [--model <model>] [--dataset <dir>] [--output <dir>]\n");
    printf("                          [--precision fp32|fp16|int8|int4] [--rank 16] [--alpha 16] [--lr 1e-4]\n");
    printf("                          [--steps 2000] [--batch 1] [--accum 1] [--threads N] [--seed 42]\n");
    printf("                          [--save-every 500] [--no-compress] [--target-modules a,b,c]\n");
    printf("                          [--no-export-adapter] [--merge] [--merged-name lumina_merged]\n");
    printf("  Lumina-Artist-GUI config-export <file> [same overrides as train]\n");
    printf("  Lumina-Artist-GUI config-import <file>\n");
    printf("  Lumina-Artist-GUI generate --model <model> --prompt <text> [--output out.png]\n");
    printf("                              [--width 512] [--height 512] [--steps 20] [--cfg 7] [--seed 42]\n");
    printf("                              [--adapter <lora>[:weight]]...   (stack LoRA adapters on the base model)\n");
    printf("  Lumina-Artist-GUI merge --model <base> --adapter <lora>[:weight]... [--output out.safetensors]\n");
    printf("  Lumina-Artist-GUI compress <input> [output.lumina] [level]\n");
    printf("  Lumina-Artist-GUI --self-test    render the UI headlessly and exit\n");
}

int console_train(int argc, char** argv) {
    lumina::TrainingConfig config;
    std::string config_file;
    if (cli_value(argc, argv, "--config", config_file)) {
        std::string error;
        if (!lumina::load_training_config(config_file, config, &error)) {
            fprintf(stderr, "train: %s\n", error.c_str());
            return 1;
        }
    }
    apply_cli_overrides(argc, argv, config);
    if (config.model_path.empty() || config.dataset_dir.empty()) {
        fprintf(stderr, "train: --model and --dataset are required (or provide --config)\n");
        return 1;
    }
    printf("training %s on %s (precision %s, threads %d)\n",
           config.model_path.c_str(), config.dataset_dir.c_str(),
           lumina::train_precision_name(config.precision), config.num_threads);
    lumina::TrainingResult result = lumina::train_lora(config, [](const lumina::TrainingProgress& progress) {
        if (progress.phase == "training" && progress.step % 10 == 0) {
            printf("  step %d/%d loss=%.5f\n", progress.step, progress.total_steps, progress.loss);
        }
        return true;
    });
    if (!result.ok) {
        fprintf(stderr, "training failed: %s\n", result.error.c_str());
        return 1;
    }
    printf("done: %d steps, last loss %.5f\n", result.steps_completed, result.last_loss);
    if (!result.final_checkpoint.empty()) printf("adapter: %s\n", result.final_checkpoint.c_str());
    if (!result.merged_model.empty()) printf("merged model: %s\n", result.merged_model.c_str());
    return 0;
}

int console_config_export(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "config-export: <file>\n"); return 1; }
    lumina::TrainingConfig config;
    std::string base;
    if (cli_value(argc, argv, "--config", base)) {
        std::string error;
        if (!lumina::load_training_config(base, config, &error)) {
            fprintf(stderr, "config-export: %s\n", error.c_str());
            return 1;
        }
    }
    apply_cli_overrides(argc, argv, config);
    std::string error;
    if (!lumina::save_training_config(config, argv[2], &error)) {
        fprintf(stderr, "config-export: %s\n", error.c_str());
        return 1;
    }
    printf("wrote %s\n", argv[2]);
    return 0;
}

int console_config_import(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "config-import: <file>\n"); return 1; }
    lumina::TrainingConfig config;
    std::string error;
    if (!lumina::load_training_config(argv[2], config, &error)) {
        fprintf(stderr, "config-import: %s\n", error.c_str());
        return 1;
    }
    printf("model     : %s\n", config.model_path.c_str());
    printf("dataset   : %s\n", config.dataset_dir.c_str());
    printf("output    : %s\n", config.output_dir.c_str());
    printf("precision : %s\n", lumina::train_precision_name(config.precision));
    printf("steps     : %d\n", config.max_steps);
    printf("threads   : %d\n", config.num_threads);
    printf("save every: %d\n", config.save_every_steps);
    return 0;
}

int console_generate(int argc, char** argv) {
    std::string model, prompt, output = "output.png";
    cli_value(argc, argv, "--model", model);
    cli_value(argc, argv, "--prompt", prompt);
    cli_value(argc, argv, "--output", output);
    if (model.empty()) { fprintf(stderr, "generate: --model is required\n"); return 1; }
    const int width  = cli_int(argc, argv, "--width", 512);
    const int height = cli_int(argc, argv, "--height", 512);
    const int steps  = cli_int(argc, argv, "--steps", 20);
    const int seed   = cli_int(argc, argv, "--seed", 42);
    const float cfg  = cli_float(argc, argv, "--cfg", 7.0f);

    std::vector<std::string> adapter_paths;
    std::vector<float> adapter_weights;
    for (int i = 0; i < argc; ++i) {
        if (std::strcmp(argv[i], "--adapter") == 0 && i + 1 < argc) {
            std::string path;
            float weight = 1.0f;
            split_adapter_spec(argv[++i], path, weight);
            adapter_paths.push_back(path);
            adapter_weights.push_back(weight);
        }
    }
    std::vector<sd_lora_t> loras;
    loras.reserve(adapter_paths.size());
    for (size_t i = 0; i < adapter_paths.size(); ++i) {
        loras.push_back({ false, adapter_weights[i], adapter_paths[i].c_str() });
    }

    sd_ctx_params_t ctx_params;
    sd_ctx_params_init(&ctx_params);
    ctx_params.model_path  = model.c_str();
    ctx_params.n_threads   = cli_int(argc, argv, "--threads", 0);
    ctx_params.enable_mmap = true;
    sd_ctx_t* ctx = new_sd_ctx(&ctx_params);
    if (ctx == nullptr) { fprintf(stderr, "generate: failed to load %s\n", model.c_str()); return 1; }

    sd_img_gen_params_t gen;
    sd_img_gen_params_init(&gen);
    gen.prompt = prompt.c_str();
    gen.negative_prompt = "";
    gen.width = width;
    gen.height = height;
    gen.seed = seed;
    gen.batch_count = 1;
    gen.sample_params.sample_steps = steps;
    gen.sample_params.guidance.txt_cfg = cfg;
    if (!loras.empty()) {
        gen.loras      = loras.data();
        gen.lora_count = (uint32_t) loras.size();
        printf("adapters: %d\n", (int) loras.size());
    }

    sd_image_t* images = nullptr;
    int count          = 0;
    const bool ok      = generate_image(ctx, &gen, &images, &count);
    if (ok && count > 0 && images != nullptr) {
        write_image_to_file(output, images[0].data, (int) images[0].width, (int) images[0].height, (int) images[0].channel);
        printf("wrote %s\n", output.c_str());
    } else {
        fprintf(stderr, "generate: failed\n");
    }
    if (images != nullptr) free_sd_images(images, count);
    free_sd_ctx(ctx);
    return ok ? 0 : 1;
}

// Merge trained adapters into a base checkpoint (console-only helper).
int console_merge(int argc, char** argv) {
    std::string model, output, type_str;
    if (!cli_value(argc, argv, "--model", model)) {
        fprintf(stderr, "merge: --model <base> is required\n");
        return 1;
    }
    std::vector<std::string> specs;
    for (int i = 0; i < argc - 1; ++i) {
        if (std::strcmp(argv[i], "--adapter") == 0) specs.push_back(argv[i + 1]);
    }
    if (specs.empty()) {
        fprintf(stderr, "merge: at least one --adapter <path>[:weight] is required\n");
        return 1;
    }
    cli_value(argc, argv, "--output", output);
    cli_value(argc, argv, "--type", type_str);
    // A blocked-quantized base cannot be written as safetensors, so default a
    // `.gguf` base to a `.gguf` output (or pass `--type f16` to dequantize).
    const std::string default_ext = to_lower(model).find(".gguf") != std::string::npos ? ".gguf" : ".safetensors";
    if (output.empty()) output = fs::path(model).replace_extension().string() + "_merged" + default_ext;
    if (!fs::path(output).has_extension()) output += default_ext;

    std::vector<std::string> paths;
    std::vector<sd_lora_t> loras;
    paths.reserve(specs.size());
    for (const std::string& spec : specs) {
        std::string path;
        float weight = 1.0f;
        split_adapter_spec(spec, path, weight);
        paths.push_back(path);
        loras.push_back({ false, weight, paths.back().c_str() });
    }
    sd_type_t output_type = SD_TYPE_COUNT;
    if (!type_str.empty()) {
        output_type = str_to_sd_type(type_str.c_str());
        if (output_type == SD_TYPE_COUNT) { fprintf(stderr, "merge: invalid --type '%s'\n", type_str.c_str()); return 1; }
    }
    const int threads = cli_int(argc, argv, "--threads", 0);
    printf("merge: base=%s adapters=%zu -> %s\n", model.c_str(), loras.size(), output.c_str());
    if (!convert_with_components(model.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, output.c_str(),
                                output_type, nullptr, false, threads, loras.data(), (int) loras.size())) {
        fprintf(stderr, "merge: failed\n");
        return 1;
    }
    printf("merged model: %s\n", output.c_str());
    if (cli_flag(argc, argv, "--compress")) {
        char error[512] = { 0 };
        const std::string lumina = output + ".lumina";
        if (sd_lumina_compress(output.c_str(), lumina.c_str(), cli_int(argc, argv, "--lumina-level", 6), error, sizeof(error))) {
            printf("lumina: %s\n", lumina.c_str());
        } else {
            fprintf(stderr, "compress failed: %s\n", error);
        }
    }
    return 0;
}

int console_compress(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "compress: <input> [output.lumina] [level]\n"); return 1; }
    const std::string input  = argv[2];
    const std::string output = argc >= 4 ? argv[3] : input + ".lumina";
    const int level          = argc >= 5 ? std::atoi(argv[4]) : 6;
    char error[512] = { 0 };
    if (!sd_lumina_compress(input.c_str(), output.c_str(), level, error, sizeof(error))) {
        fprintf(stderr, "compress: %s\n", error);
        return 1;
    }
    printf("compressed %s -> %s\n", input.c_str(), output.c_str());
    return 0;
}

int run_console(int argc, char** argv) {
    attach_parent_console();
    const std::string command = argv[1];
    if (command == "train") return console_train(argc, argv);
    if (command == "config-export") return console_config_export(argc, argv);
    if (command == "config-import") return console_config_import(argc, argv);
    if (command == "generate") return console_generate(argc, argv);
    if (command == "merge") return console_merge(argc, argv);
    if (command == "compress") return console_compress(argc, argv);
    print_console_usage();
    return (command == "--help" || command == "-h" || command == "help") ? 0 : 1;
}

// ===========================================================================
// Desktop UI state
// ===========================================================================

enum class StatusKind {
    Info,
    Success,
    Error,
};

// Generation presets mirrored from the WebUI route table.
struct RoutePreset {
    int steps;
    float cfg;
    int sampler;
    int width;
    int height;
    int native;
    bool lightning;
};

const RoutePreset kRoutePresets[3] = {
    { 24, 7.0f, DPMPP2M_SAMPLE_METHOD, 512, 512, 512, false },   // sd15
    { 25, 7.0f, DPMPP2M_SAMPLE_METHOD, 1024, 1024, 1024, false },  // sdxl
    { 4, 1.0f, EULER_SAMPLE_METHOD, 1024, 1024, 1024, true },    // sdxl + lightning
};

struct AppState {
    // model / paths
    char model_path[1024] = "";
    char vae_path[1024]   = "";
    char models_dir[1024] = "";
    char output_dir[1024] = "";

    // generation
    char prompt[8192]          = "";
    char negative_prompt[4096] = "";
    int width       = 512;
    int height      = 512;
    int steps       = 20;
    int seed        = 42;
    float cfg       = 7.0f;
    int sampler     = DPMPP2M_SAMPLE_METHOD;
    int batch_count = 1;

    // img2img
    char init_image_path[1024] = "";
    char mask_image_path[1024] = "";
    float strength = 0.75f;

    // compression
    int compress_level = 6;

    // route / strategy (0 auto, 1 sd15, 2 sdxl, 3 lightning, 4 custom)
    int route              = 0;
    bool large_canvas      = true;
    bool lightning_enabled = true;
    int upscale_factor     = 4;
    char lora_path[1024]     = "";
    char upscaler_path[1024] = "";
    std::string family = "sd15";
    std::string lightning_file;
    std::string upscaler_file;
    std::string taesd_file;
    bool taesd_enabled       = false;
    bool vae_tiling_enabled  = false;
    // True when lora_path was filled from the auto-detected Lightning LoRA.
    // Cleared as soon as the user edits the path, so model switches can safely
    // drop an adapter that belongs to the previous model family.
    bool lora_path_auto = false;

    // Stackable LoRA adapters applied together with the base model.
    struct AdapterSlot {
        char path[1024];
        float weight;
        bool enabled;
        AdapterSlot() : path{}, weight(1.0f), enabled(true) {}
    };
    std::vector<AdapterSlot> adapters;
    std::map<std::string, AdapterMeta> adapter_meta;

    // model list
    std::vector<std::string> models;
    std::vector<std::string> lora_files;
    int model_index = -1;
    int lora_add_index = 0;
    double last_models_refresh = -10.0;
    bool model_combo_open = false;

    // navigation sidebar
    int section            = 0;  // 0 generate, 1 compress, 2 about
    bool sidebar_collapsed = false;
    bool section_initialized = false;
    // small UI animations
    float content_fade = 0.0f;
    int last_section   = -1;
    float preview_fade = 1.0f;

    // status
    std::mutex mtx;
    std::string status;
    StatusKind status_kind = StatusKind::Info;
    bool busy              = false;
    bool cancel_requested  = false;
    std::string busy_label;
    float progress = 0.0f;

    // latest generated image (owned by the UI thread)
    std::vector<uint8_t> image_rgba;
    int image_w  = 0;
    int image_h  = 0;
    bool image_dirty = false;
    std::string last_saved;

    std::mutex drop_mtx;
    std::string pending_drop;

    void set_status(const std::string& message, StatusKind kind = StatusKind::Info) {
        std::lock_guard<std::mutex> lock(mtx);
        status      = message;
        status_kind = kind;
    }

    void refresh_models() {
        models = list_model_files(models_dir);
        model_index = -1;
        for (size_t i = 0; i < models.size(); ++i) {
            if (_stricmp(models[i].c_str(), model_path) == 0) {
                model_index = (int) i;
                break;
            }
        }
    }

    bool has_lightning_lora() const { return !lightning_file.empty(); }
    bool has_lightning() const { return family == "sdxl" && has_lightning_lora(); }

    bool has_family_model(const char* wanted_family) const {
        const bool want_xl = std::strcmp(wanted_family, "sdxl") == 0;
        if (model_path[0] != '\0' && model_path_is_sdxl(model_path) == want_xl) {
            return true;
        }
        for (const auto& model : models) {
            if (model_path_is_sdxl(model) == want_xl) {
                return true;
            }
        }
        return false;
    }

    bool select_model_for_family(const char* wanted_family) {
        const bool want_xl = std::strcmp(wanted_family, "sdxl") == 0;
        if (model_path[0] != '\0' && model_path_is_sdxl(model_path) == want_xl) {
            refresh_auto_lightning();
            return true;
        }
        for (size_t i = 0; i < models.size(); ++i) {
            if (model_path_is_sdxl(models[i]) != want_xl) {
                continue;
            }
            copy_to_buffer(model_path, sizeof(model_path), models[i]);
            model_index = (int) i;
            update_family();
            refresh_auto_lightning();
            return true;
        }
        return false;
    }
    bool upscaler_available() const { return upscaler_path[0] != '\0'; }

    // -1 means "custom": keep the user's parameters untouched.
    int resolved_preset() const {
        switch (route) {
            case 1: return 0;
            case 2: return 1;
            case 3: return has_lightning() ? 2 : -1;
            case 0: return family == "sdxl" ? (has_lightning() ? 2 : 1) : 0;
            default: return -1;
        }
    }

    int native_resolution() const {
        const int preset = resolved_preset();
        return preset >= 0 ? kRoutePresets[preset].native : (family == "sdxl" ? 1024 : 512);
    }

    void refresh_taesd() {
        const bool want_xl = family == "sdxl";
        const std::vector<std::string> exclude = want_xl
                                                     ? std::vector<std::string>{ "encoder" }
                                                     : std::vector<std::string>{ "xl", "encoder" };
        const std::vector<std::string> base = want_xl
                                                  ? std::vector<std::string>{ "taesdxl", "decoder" }
                                                  : std::vector<std::string>{ "taesd", "decoder" };

        std::vector<std::string> preferred = base;
        preferred.push_back("safetensors");
        taesd_file = find_file_containing(models_dir, preferred, exclude);
        if (taesd_file.empty()) {
            taesd_file = find_file_containing(models_dir, base, exclude);
        }
        if (taesd_file.empty()) {
            taesd_enabled = false;
        }
    }

    bool has_taesd() const { return !taesd_file.empty(); }

    void update_family() {
        family = model_path_is_sdxl(model_path) ? "sdxl" : "sd15";
        refresh_taesd();
    }

    // Lightning LoRAs in the model folder target SDXL. Applying one to an
    // SD1.5 checkpoint makes ggml abort deep inside a convolution, so only
    // auto-select a Lightning adapter for the matching model family. A path
    // typed by the user is never overwritten (lora_path_auto == false).
    void refresh_auto_lightning() {
        // Keep the detected file even for SD1.5 so the route card can tell
        // whether a Lightning route is available; only auto-select it for SDXL.
        const std::string detected = find_file_containing(models_dir, { "lightning" });
        lightning_file = detected;

        if (family != "sdxl") {
            if (lora_path_auto) {
                lora_path[0]   = '\0';
                lora_path_auto = false;
            }
            return;
        }

        if (lora_path_auto) {
            if (detected.empty()) {
                lora_path[0]   = '\0';
                lora_path_auto = false;
            } else if (detected != lora_path) {
                copy_to_buffer(lora_path, sizeof(lora_path), detected);
            }
        } else if (lora_path[0] == '\0' && !detected.empty()) {
            copy_to_buffer(lora_path, sizeof(lora_path), detected);
            lora_path_auto = true;
        }
    }

    void reset_route_if_mismatch() {
        const bool mismatch = (route == 1 && family != "sd15") ||
                              ((route == 2 || route == 3) && family != "sdxl");
        if (mismatch) {
            route             = 0;
            lightning_enabled = has_lightning();
        }
    }

    void apply_route_preset(bool reapply_size) {
        const int preset = resolved_preset();
        if (preset < 0) return;
        const RoutePreset& p = kRoutePresets[preset];
        if (reapply_size) { width = p.width; height = p.height; }
        steps   = p.steps;
        cfg     = p.cfg;
        sampler = p.sampler;
    }

    bool use_large_canvas() const {
        return large_canvas && upscaler_available() &&
               std::max(align64(width), align64(height)) > native_resolution();
    }

    void refresh_assets() {
        refresh_models();
        lora_files   = list_lora_files(models_dir);
        adapter_meta = load_adapter_meta(models_dir);
        update_family();
        refresh_auto_lightning();
        upscaler_file = find_file_containing(models_dir, { "esrgan", "x4" });
        if (upscaler_file.empty()) {
            upscaler_file = find_file_containing(models_dir, { "esrgan" });
        }
        if (upscaler_path[0] == '\0' && !upscaler_file.empty()) {
            copy_to_buffer(upscaler_path, sizeof(upscaler_path), upscaler_file);
        }
    }

    // Re-scan the model directory at most a couple of times per second so files
    // copied into the folder show up without a manual refresh. Skipped while a
    // combo popup is open so its item list stays stable.
    void maybe_refresh_models(bool popup_open, bool busy) {
        // Never touch model/adapter paths while a worker is reading them.
        if (popup_open || busy) return;
        const double now = ImGui::GetTime();
        if (now - last_models_refresh < 1.5) return;
        last_models_refresh = now;
        refresh_assets();
    }
};

AppState g_app;
lumina::gui::PreviewTexture g_preview;

// Auto-fill an adapter's prompt trigger words and recommended settings when it
// is selected. Additive only: the trigger is prepended once and existing
// values are only overwritten when the metadata provides a value.
void apply_adapter_template(AppState& app, const std::string& path) {
    const auto it = app.adapter_meta.find(adapter_display_name(path));
    if (it == app.adapter_meta.end()) return;
    const AdapterMeta& meta = it->second;
    if (!meta.trigger.empty()) {
        const std::string prompt = app.prompt;
        if (prompt.find(meta.trigger) == std::string::npos) {
            std::string merged = meta.trigger;
            if (!prompt.empty()) merged += ", " + prompt;
            copy_to_buffer(app.prompt, sizeof(app.prompt), merged);
        }
    }
    if (meta.steps > 0) app.steps = meta.steps;
    if (meta.cfg > 0.0f) app.cfg = meta.cfg;
    if (!meta.sampler.empty()) {
        for (int i = 0; i < SAMPLE_METHOD_COUNT; ++i) {
            if (meta.sampler == sample_method_to_str[i]) { app.sampler = i; break; }
        }
    }
}
std::atomic<sd_ctx_t*> g_active_ctx{ nullptr };
std::mutex g_active_ctx_mtx;

void generation_progress_callback(int step, int steps, float time, void* data) {
    (void) time;
    (void) data;
    if (steps <= 0) return;
    float value = static_cast<float>(step) / static_cast<float>(steps);
    value       = std::max(0.0f, std::min(1.0f, value));
    std::lock_guard<std::mutex> lock(g_app.mtx);
    g_app.progress = value;
}

struct ProgressCallbackGuard {
    ProgressCallbackGuard() { sd_set_progress_callback(generation_progress_callback, nullptr); }
    ~ProgressCallbackGuard() { sd_set_progress_callback(nullptr, nullptr); }
    ProgressCallbackGuard(const ProgressCallbackGuard&)            = delete;
    ProgressCallbackGuard& operator=(const ProgressCallbackGuard&) = delete;
};

// Clears the cancel-handle before the context unique_ptr frees the engine.
// Declared after the context holder so it is destroyed first during unwinding.
class ActiveContextGuard {
public:
    explicit ActiveContextGuard(sd_ctx_t* ctx) {
        std::lock_guard<std::mutex> lock(g_active_ctx_mtx);
        g_active_ctx.store(ctx);
    }
    ~ActiveContextGuard() {
        std::lock_guard<std::mutex> lock(g_active_ctx_mtx);
        g_active_ctx.store(nullptr);
    }
    ActiveContextGuard(const ActiveContextGuard&)            = delete;
    ActiveContextGuard& operator=(const ActiveContextGuard&) = delete;
};

struct SdImageGuard {
    sd_image_t& image;
    ~SdImageGuard() {
        if (image.data != nullptr) {
            std::free(image.data);
            image.data = nullptr;
        }
    }
};

struct SdImageArrayGuard {
    sd_image_t*& images;
    int& count;
    ~SdImageArrayGuard() {
        if (images != nullptr) {
            free_sd_images(images, count);
            images = nullptr;
            count  = 0;
        }
    }
};

template <typename T>
T clamp_value(T value, T low, T high) {
    return std::max(low, std::min(high, value));
}

// ===========================================================================
// Worker tasks
// ===========================================================================

void set_image(const sd_image_t& image) {
    std::lock_guard<std::mutex> lock(g_app.mtx);
    g_app.image_w = (int) image.width;
    g_app.image_h = (int) image.height;
    g_app.image_rgba.resize((size_t) g_app.image_w * g_app.image_h * 4);
    for (int i = 0; i < g_app.image_w * g_app.image_h; ++i) {
        const uint8_t* src = image.data + (size_t) i * image.channel;
        const uint8_t r = src[0];
        const uint8_t g = image.channel > 1 ? src[1] : r;
        const uint8_t b = image.channel > 2 ? src[2] : r;
        g_app.image_rgba[(size_t) i * 4 + 0] = r;
        g_app.image_rgba[(size_t) i * 4 + 1] = g;
        g_app.image_rgba[(size_t) i * 4 + 2] = b;
        g_app.image_rgba[(size_t) i * 4 + 3] = 255;
    }
    g_app.image_dirty = true;
}

void finish_task() {
    std::lock_guard<std::mutex> lock(g_app.mtx);
    g_app.busy = false;
    g_app.progress = 0.0f;
    g_app.busy_label.clear();
}

void run_generate_task_impl() {
    AppState& app = g_app;
    ProgressCallbackGuard progress_guard;

    const int native       = app.native_resolution();
    const int target_w     = align64(app.width);
    const int target_h     = align64(app.height);
    const bool upscale_canvas = app.use_large_canvas();

    int gen_w = target_w;
    int gen_h = target_h;
    if (upscale_canvas) {
        const float factor = (float) native / (float) std::max(target_w, target_h);
        gen_w = align64((int) std::lround(target_w * factor));
        gen_h = align64((int) std::lround(target_h * factor));
    }

    // img2img: load the optional init / mask image at the generation size. The
    // engine resizes/preprocesses them to match the request.
    sd_image_t init_image{};
    sd_image_t mask_image{};
    SdImageGuard init_guard{init_image};
    SdImageGuard mask_guard{mask_image};
    const bool have_init = app.init_image_path[0] != '\0';
    if (have_init) {
        if (!load_sd_image_from_file(&init_image, app.init_image_path, gen_w, gen_h, 0)) {
            app.set_status(std::string(tr().failed) + "  " + tr().init_image, StatusKind::Error);
            return;
        }
        if (app.mask_image_path[0] != '\0') {
            load_sd_image_from_file(&mask_image, app.mask_image_path, gen_w, gen_h, 1);
        }
    }

    sd_ctx_params_t ctx_params;
    sd_ctx_params_init(&ctx_params);
    ctx_params.model_path  = app.model_path;
    ctx_params.vae_path    = app.vae_path[0] != '\0' ? app.vae_path : nullptr;
    ctx_params.n_threads   = 0;
    ctx_params.enable_mmap = true;

    // Optional low-memory decode. The file is discovered from the model
    // folder; TAESD/TAESDXL is selected by the current model family.
    const std::string taesd_path = app.taesd_enabled ? app.taesd_file : std::string();
    ctx_params.taesd_path = taesd_path.empty() ? nullptr : taesd_path.c_str();

    sd_ctx_t* ctx = new_sd_ctx(&ctx_params);
    if (ctx == nullptr) {
        app.set_status(tr().model_load_failed, StatusKind::Error);
        return;
    }
    std::unique_ptr<sd_ctx_t, decltype(&free_sd_ctx)> ctx_holder(ctx, &free_sd_ctx);
    ActiveContextGuard active_ctx(ctx);

    // Adapters: the auto-detected Lightning file (gated by its checkbox) plus
    // every enabled user adapter, in the order shown by the UI.
    std::vector<sd_lora_t> loras;
    const bool lightning_matches = app.lora_path[0] != '\0' && !app.lightning_file.empty() &&
                                   _stricmp(app.lora_path, app.lightning_file.c_str()) == 0;
    const bool route_allows_auto_lightning = app.route == 0 || app.route == 3 || app.route == 4;
    const bool auto_lightning_allowed = !app.lora_path_auto ||
                                        (app.family == "sdxl" && route_allows_auto_lightning);
    if (app.lora_path[0] != '\0' && auto_lightning_allowed &&
        (app.lightning_enabled || !lightning_matches)) {
        loras.push_back({ false, 1.0f, app.lora_path });
    }
    for (const auto& adapter : app.adapters) {
        if (adapter.enabled && adapter.path[0] != '\0') {
            loras.push_back({ false, adapter.weight, adapter.path });
        }
    }

    sd_img_gen_params_t gen;
    sd_img_gen_params_init(&gen);
    if (app.vae_tiling_enabled) {
        gen.vae_tiling_params.enabled    = true;
        gen.vae_tiling_params.rel_size_w = 2.0f;
        gen.vae_tiling_params.rel_size_h = 2.0f;
    }
    gen.prompt             = app.prompt;
    gen.negative_prompt    = app.negative_prompt;
    gen.width              = gen_w;
    gen.height             = gen_h;
    gen.seed               = app.seed;
    gen.batch_count        = clamp_value(app.batch_count, 1, 8);
    gen.sample_params.sample_method = (enum sample_method_t) app.sampler;
    gen.sample_params.sample_steps  = app.steps;
    gen.sample_params.guidance.txt_cfg = app.cfg;
    if (!loras.empty()) {
        gen.loras      = loras.data();
        gen.lora_count = (uint32_t) loras.size();
    }
    if (have_init) {
        gen.init_image = init_image;
        gen.strength   = clamp_value(app.strength, 0.0f, 1.0f);
        if (mask_image.data != nullptr) gen.mask_image = mask_image;
    }

    sd_image_t* images = nullptr;
    int count          = 0;
    SdImageArrayGuard images_guard{images, count};
    const bool ok      = generate_image(ctx, &gen, &images, &count);

    if (ok && count > 0 && images != nullptr) {
        // Optional large-canvas strategy: generate at the native size, run the
        // ESRGAN upscaler, then resize back to the requested resolution.
        sd_image_t* up_images = nullptr;
        int up_count          = 0;
        SdImageArrayGuard up_guard{up_images, up_count};
        bool have_upscaled    = false;
        if (upscale_canvas) {
            app.set_status(tr().upscaling, StatusKind::Info);
            upscaler_ctx_t* up = new_upscaler_ctx(app.upscaler_path, false, 0, 0, nullptr, nullptr);
            if (up != nullptr) {
                const int factor = app.upscale_factor > 0 ? app.upscale_factor : get_upscale_factor(up);
                if (upscale(up, images[0], (uint32_t) factor, &up_images, &up_count) &&
                    up_count > 0 && up_images != nullptr && up_images[0].data != nullptr) {
                    have_upscaled = true;
                }
                free_upscaler_ctx(up);
            }
        }

        sd_image_t result{};
        bool result_owned = false;
        if (have_upscaled) {
            if (std::max(target_w, target_h) < std::max((int) up_images[0].width, (int) up_images[0].height)) {
                app.set_status(tr().resizing, StatusKind::Info);
                result       = resize_image(up_images[0], target_w, target_h);
                result_owned = result.data != nullptr;
            } else {
                result = up_images[0];
            }
        } else {
            result = images[0];
        }

        if (result.data != nullptr) {
            set_image(result);
            std::string dir = app.output_dir[0] != '\0' ? app.output_dir : exe_directory();
            std::error_code ec;
            fs::create_directories(fs::u8path(dir), ec);
            const std::string output = (fs::path(dir) / timestamp_name(".png")).string();
            if (write_image_to_file(output, result.data, (int) result.width,
                                    (int) result.height, (int) result.channel)) {
                std::lock_guard<std::mutex> lock(app.mtx);
                app.last_saved  = output;
                app.status      = std::string(tr().image_generated) + "  " +
                                  std::to_string((int) result.width) + "x" +
                                  std::to_string((int) result.height) + "  " + file_name(output);
                app.status_kind = StatusKind::Success;
            } else {
                app.set_status(tr().image_generated, StatusKind::Success);
            }
        } else {
            app.set_status(tr().image_failed, StatusKind::Error);
        }

        if (result_owned) std::free(result.data);
    } else {
        app.set_status(tr().image_failed, StatusKind::Error);
    }
}

void run_generate_task() {
    try {
        run_generate_task_impl();
    } catch (const std::exception& error) {
        g_app.set_status(std::string(tr().image_failed) + ": " + error.what(), StatusKind::Error);
    } catch (...) {
        g_app.set_status(tr().image_failed, StatusKind::Error);
    }
    finish_task();
}

void run_compress_task() {
    AppState& app = g_app;
    const std::string input  = app.model_path;
    const std::string output = input + ".lumina";
    char error[512] = { 0 };
    if (sd_lumina_compress(input.c_str(), output.c_str(), app.compress_level, error, sizeof(error))) {
        app.set_status(std::string(tr().compressed_to) + output, StatusKind::Success);
    } else {
        app.set_status(std::string(tr().compression_failed) + error, StatusKind::Error);
    }
    finish_task();
}

void start_task(void (*fn)(), const std::string& label) {
    {
        std::lock_guard<std::mutex> lock(g_app.mtx);
        if (g_app.busy) {
            g_app.status      = tr().busy;
            g_app.status_kind = StatusKind::Info;
            return;
        }
        g_app.busy             = true;
        g_app.cancel_requested = false;
        g_app.progress         = 0.0f;
        g_app.busy_label       = label;
    }
    try {
        std::thread(fn).detach();
    } catch (const std::exception& error) {
        std::lock_guard<std::mutex> lock(g_app.mtx);
        g_app.status      = std::string(tr().image_failed) + ": " + error.what();
        g_app.status_kind = StatusKind::Error;
        g_app.busy        = false;
        g_app.progress    = 0.0f;
        g_app.busy_label.clear();
    }
}

// ===========================================================================
// UI drawing
// ===========================================================================

void process_drop(AppState& app);

// Left navigation column shared by every section. Mirrors the reference
// sidebar: a brand row with a collapse toggle, vector-icon navigation items and
// the language/theme selectors pinned to the bottom.
void draw_sidebar(AppState& app) {
    const Strings& s = tr();
    const float scale = ui_scale();
    const bool collapsed = app.sidebar_collapsed;
    const ImVec4 accent = lumina::gui::accent_color();

    const float target_w = sidebar_width(collapsed);
    const float width_now = animate_value(ImGui::GetID("##sidebar_w"), target_w, 13.0f, target_w);
    ImGui::BeginChild("##sidebar", ImVec2(width_now, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);

    const float toggle = 26.0f * scale;
    if (collapsed) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetWindowWidth() - toggle) * 0.5f);
        if (lumina::gui::collapse_button(true, toggle)) app.sidebar_collapsed = false;
        ImGui::Spacing();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetWindowWidth() - ImGui::CalcTextSize("LA").x) * 0.5f);
        ImGui::TextColored(accent, "LA");
    } else {
        ImGui::BeginGroup();
        ImGui::TextColored(accent, "Lumina Artist GUI");
        ImGui::TextDisabled("%s", sd_version());
        ImGui::EndGroup();
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - toggle - ImGui::GetStyle().WindowPadding.x);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4.0f * scale);
        if (lumina::gui::collapse_button(false, toggle)) app.sidebar_collapsed = true;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (nav_item(s.tab_generate, NavIcon::Image, app.section == 0, collapsed)) app.section = 0;
    if (nav_item(s.tab_compress, NavIcon::Archive, app.section == 1, collapsed)) app.section = 1;
    if (nav_item(s.tab_about, NavIcon::Info, app.section == 2, collapsed)) app.section = 2;

    // Language / theme controls at the bottom of the column. The height must
    // include both labels and both combos, otherwise the last row is pushed
    // below the child and looks like it is "outside" the sidebar.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float controls_h = collapsed
                                 ? 2.0f * ImGui::GetFrameHeightWithSpacing() - style.ItemSpacing.y
                                 : 2.0f * ImGui::GetTextLineHeightWithSpacing() +
                                       2.0f * ImGui::GetFrameHeightWithSpacing() - style.ItemSpacing.y;
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - controls_h - style.WindowPadding.y);

    const Lang langs[] = { Lang::English, Lang::Chinese };
    const char* theme_items[] = { s.theme_system, s.theme_light, s.theme_dark };
    if (collapsed) {
        int lang_index = lumina::gui::current_lang() == Lang::Chinese ? 1 : 0;
        if (ImGui::Button(lang_index == 1 ? "\xE4\xB8\xAD" : "EN", ImVec2(-1.0f, 0.0f))) {
            lumina::gui::set_ui_lang(langs[1 - lang_index]);
        }
        static const char* codes[3] = { "S", "L", "D" };
        int theme_index = (int) lumina::gui::theme_mode();
        if (ImGui::Button(codes[theme_index], ImVec2(-1.0f, 0.0f))) {
            lumina::gui::set_theme_mode((ThemeMode) ((theme_index + 1) % 3));
        }
    } else {
        int lang_index = lumina::gui::current_lang() == Lang::Chinese ? 1 : 0;
        ImGui::TextDisabled("%s", s.language);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::Combo("##language", &lang_index, [](void*, int idx, const char** out) {
                *out = lumina::gui::lang_display_name(idx == 1 ? Lang::Chinese : Lang::English);
                return true;
            }, nullptr, 2)) {
            lumina::gui::set_ui_lang(langs[lang_index]);
        }
        ImGui::TextDisabled("%s", s.theme);
        int theme_index = (int) lumina::gui::theme_mode();
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::Combo("##theme", &theme_index, theme_items, 3)) {
            lumina::gui::set_theme_mode((ThemeMode) theme_index);
        }
    }

    ImGui::EndChild();
    ImGui::SameLine();
}

void draw_status_bar(AppState& app) {
    bool busy = false;
    std::string status;
    StatusKind kind = StatusKind::Info;
    float progress  = 0.0f;
    std::string label;
    std::string saved;
    {
        std::lock_guard<std::mutex> lock(app.mtx);
        busy     = app.busy;
        status   = app.status;
        kind     = app.status_kind;
        progress = app.progress;
        label    = app.busy_label;
        saved    = app.last_saved;
    }

    ImGui::BeginChild("##status", ImVec2(0, 0), true, ImGuiWindowFlags_NoScrollbar);
    if (busy) {
        const char* busy_text = label.empty() ? tr().busy : label.c_str();
        ImGui::TextColored(lumina::gui::accent_color(), "%s", busy_text);
    } else {
        const ImVec4 color = kind == StatusKind::Error   ? ImVec4(0.93f, 0.44f, 0.42f, 1.0f)
                             : kind == StatusKind::Success ? ImVec4(0.30f, 0.78f, 0.52f, 1.0f)
                                                           : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
        ImGui::TextColored(color, "%s", status.empty() ? tr().ready : status.c_str());
    }

    if (busy && progress > 0.0f) {
        ImGui::SameLine();
        ImGui::ProgressBar(progress, ImVec2(180.0f * ui_scale(), 0.0f));
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f%%", progress * 100.0f);
    }
    if (!saved.empty()) {
        ImGui::SameLine(ImGui::GetWindowWidth() - 210.0f * ui_scale());
        ImGui::TextDisabled("%s", file_name(saved).c_str());
    }
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------
// Card helpers
// ---------------------------------------------------------------------------

void begin_card(const char* id) {
    const ImVec4 bg = lumina::gui::is_dark(lumina::gui::theme_mode())
                          ? ImVec4(0.106f, 0.122f, 0.153f, 1.0f)
                          : ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
    ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY);
}

void card_heading(const char* title) {
    ImGui::TextColored(lumina::gui::accent_color(), "%s", title);
    ImGui::Spacing();
}

void end_card() {
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();
}

void draw_prompt_card(AppState& app, bool busy) {
    const Strings& s = tr();
    const float scale = ui_scale();
    begin_card("##prompt_card");
    card_heading(s.prompt);
    if (busy) ImGui::BeginDisabled();
    ImGui::InputTextMultiline("##prompt", app.prompt, sizeof(app.prompt),
                              ImVec2(-1.0f, 84.0f * scale));
    ImGui::TextDisabled("%s", s.negative_prompt);
    ImGui::InputTextMultiline("##negative", app.negative_prompt, sizeof(app.negative_prompt),
                              ImVec2(-1.0f, 56.0f * scale));
    if (busy) ImGui::EndDisabled();
    end_card();
}

// Optional img2img: pick an init image (and mask) to start from instead of
// pure noise. Empty init path keeps plain text-to-image behaviour.
void draw_img2img_card(AppState& app, bool busy) {
    const Strings& s = tr();
    const char* image_filter = "Images\0*.png;*.jpg;*.jpeg;*.webp;*.bmp\0All files\0*.*\0";

    begin_card("##img2img_card");
    card_heading(s.img2img);
    if (busy) ImGui::BeginDisabled();
    ImGui::TextDisabled("%s", s.init_image_hint);

    path_field("init_image", app.init_image_path, sizeof(app.init_image_path), s.browse_image, image_filter, false);
    if (app.init_image_path[0] != '\0') {
        field_label(s.strength);
        set_field_width(-1.0f);
        ImGui::SliderFloat("##strength", &app.strength, 0.0f, 1.0f, "%.2f");
        path_field("mask_image", app.mask_image_path, sizeof(app.mask_image_path), s.browse_image, image_filter, false);
        ImGui::Spacing();
        if (ImGui::Button((std::string(s.clear) + "##clear_img2img").c_str())) {
            app.init_image_path[0] = '\0';
            app.mask_image_path[0] = '\0';
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", s.img2img_hint);
    }
    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_model_card(AppState& app, bool busy) {
    const Strings& s = tr();
    const float scale = ui_scale();
    const char* model_filter = "Models\0*.gguf;*.safetensors;*.lumina;*.ckpt;*.pt;*.pth\0All files\0*.*\0";

    begin_card("##model_card");
    card_heading(s.model);
    if (busy) ImGui::BeginDisabled();

    bool changed = path_field("model", app.model_path, sizeof(app.model_path), s.browse_model,
                              model_filter, false);
    ImGui::TextDisabled("%s", s.model_hint);

    {
        app.maybe_refresh_models(app.model_combo_open, busy);

        std::vector<std::string> storage;
        storage.reserve(app.models.size() + 1);
        for (const auto& m : app.models) storage.push_back(file_name(m));
        // Keep a manually chosen path (outside the scanned folder) visible at the
        // top so auto-refresh never makes the combo look like it reset.
        const bool custom_current = app.model_index < 0 && app.model_path[0] != '\0';
        if (custom_current) storage.insert(storage.begin(), file_name(app.model_path));
        if (storage.empty()) storage.push_back(s.no_model_selected);

        std::vector<const char*> names;
        names.reserve(storage.size());
        for (const auto& name : storage) names.push_back(name.c_str());

        int index = app.model_index >= 0 ? app.model_index : 0;
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::Combo("##model_list", &index, names.data(), (int) names.size())) {
            const int picked = custom_current ? index - 1 : index;
            if (picked >= 0 && picked < (int) app.models.size()) {
                app.model_index = picked;
                copy_to_buffer(app.model_path, sizeof(app.model_path), app.models[picked]);
                changed = true;
            }
        }
        app.model_combo_open = ImGui::IsItemActive();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s", app.models_dir, s.auto_refresh_hint);
    }

    if (changed) {
        app.model_index = -1;
        app.update_family();
        app.refresh_auto_lightning();
        app.reset_route_if_mismatch();
        if (app.route == 0) app.apply_route_preset(false);
    }

    ImGui::Spacing();
    ImGui::TextDisabled("%s: %s", s.model_family,
                        app.family == "sdxl" ? "SDXL" : "SD1.5");
    ImGui::SameLine();
    ImGui::TextDisabled("· %s", s.auto_refresh_hint);
    if (app.has_lightning()) {
        ImGui::SameLine();
        ImGui::TextColored(lumina::gui::accent_color(), "· %s  %s", s.lora_lightning,
                           file_name(app.lightning_file).c_str());
    }

    if (ImGui::CollapsingHeader(s.models_folder)) {
        if (path_field("models_dir", app.models_dir, sizeof(app.models_dir), s.browse_folder, nullptr, true)) {
            app.refresh_assets();
        }
    }

    if (ImGui::CollapsingHeader(s.vae_optional)) {
        path_field("vae", app.vae_path, sizeof(app.vae_path), s.browse_model, model_filter, false);
    }

    ImGui::Spacing();
    ImGui::SeparatorText(s.low_memory);
    const bool taesd_available = app.has_taesd();
    if (!taesd_available) ImGui::BeginDisabled();
    ImGui::Checkbox(s.taesd, &app.taesd_enabled);
    const bool taesd_hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    if (!taesd_available) ImGui::EndDisabled();
    if (taesd_hovered) {
        ImGui::SetTooltip("%s", taesd_available ? s.taesd_hint : s.taesd_missing);
    }
    if (taesd_available) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", file_name(app.taesd_file).c_str());
    }
    ImGui::Checkbox(s.vae_tiling, &app.vae_tiling_enabled);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", s.vae_tiling_hint);
    }

    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_route_card(AppState& app, bool busy) {
    const Strings& s = tr();
    const float scale = ui_scale();
    begin_card("##route_card");
    card_heading(s.route);
    if (busy) ImGui::BeginDisabled();

    const char* labels[5] = { s.route_auto, s.route_sd15, s.route_sdxl, s.route_lightning, s.route_custom };
    const bool sd15_disabled      = !app.has_family_model("sd15");
    const bool sdxl_disabled      = !app.has_family_model("sdxl");
    const bool lightning_disabled = sdxl_disabled || !app.has_lightning_lora();
    for (int i = 0; i < 5; ++i) {
        const bool disabled = (i == 1 && sd15_disabled) ||
                              (i == 2 && sdxl_disabled) ||
                              (i == 3 && lightning_disabled);
        if (disabled) ImGui::BeginDisabled();
        if (ImGui::Selectable(labels[i], app.route == i)) {
            app.route = i;
            if (i == 1) {
                app.select_model_for_family("sd15");
                app.lightning_enabled = false;
            } else if (i == 2) {
                app.select_model_for_family("sdxl");
                app.lightning_enabled = false;
            } else if (i == 3) {
                app.select_model_for_family("sdxl");
                app.lightning_enabled = true;
            } else if (i == 0) {
                app.lightning_enabled = app.has_lightning();
            }
            if (i != 4) app.apply_route_preset(true);
        }
        if (disabled) ImGui::EndDisabled();
    }

    const int preset = app.resolved_preset();
    if (preset >= 0) {
        const RoutePreset& p = kRoutePresets[preset];
        ImGui::Spacing();
        ImGui::TextDisabled("%s %d · %s %.1f · %s", s.steps, p.steps, s.cfg_scale, p.cfg,
                            sample_method_to_str[p.sampler]);
    }
    ImGui::TextDisabled("%s: %d", s.native_resolution, app.native_resolution());

    // Advanced: auto-detected Lightning LoRA (or a manual override) and the
    // upscaler. Additional stackable adapters live in their own card.
    if (ImGui::CollapsingHeader(s.lora_lightning)) {
        if (path_field("lora", app.lora_path, sizeof(app.lora_path), s.browse_model,
                       "Models\0*.gguf;*.safetensors;*.lumina;*.ckpt;*.pt;*.pth\0All files\0*.*\0", false)) {
            app.lora_path_auto = false;
        }
        if (app.has_lightning()) {
            ImGui::Checkbox(s.lora_lightning, &app.lightning_enabled);
            ImGui::TextDisabled("%s: %s", s.auto_detected, file_name(app.lightning_file).c_str());
        }
    }
    if (ImGui::CollapsingHeader(s.upscaler)) {
        path_field("upscaler", app.upscaler_path, sizeof(app.upscaler_path), s.browse_model,
                   "Models\0*.gguf;*.safetensors;*.lumina;*.ckpt;*.pt;*.pth\0All files\0*.*\0", false);
        if (!app.upscaler_file.empty() && app.upscaler_path[0] == '\0') {
            ImGui::TextDisabled("%s: %s", s.auto_detected, file_name(app.upscaler_file).c_str());
        }
    }

    const bool can_upscale = app.upscaler_available();
    if (!can_upscale) ImGui::BeginDisabled();
    ImGui::Checkbox(s.large_canvas, &app.large_canvas);
    if (!can_upscale) ImGui::EndDisabled();

    // Resolution strategy preview.
    const int target_w = align64(app.width);
    const int target_h = align64(app.height);
    const int native   = app.native_resolution();
    char hint[320] = { 0 };
    const bool warns = app.model_path[0] != '\0' && !app.upscaler_available() &&
                       std::max(target_w, target_h) > native && !app.use_large_canvas();
    if (app.use_large_canvas()) {
        const float factor = (float) native / (float) std::max(target_w, target_h);
        const int gen_w = align64((int) std::lround(target_w * factor));
        const int gen_h = align64((int) std::lround(target_h * factor));
        std::snprintf(hint, sizeof(hint), s.strategy_upscale, gen_w, gen_h, app.upscale_factor, target_w, target_h);
    } else {
        std::snprintf(hint, sizeof(hint), s.strategy_direct, target_w, target_h);
    }

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
    ImGui::BeginChild("##strategy", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY);
    ImGui::TextDisabled("%s", s.strategy);
    ImGui::TextWrapped("%s", hint);
    if (warns) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.72f, 0.30f, 1.0f));
        ImGui::TextWrapped("%s", s.strategy_warn);
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    if (busy) ImGui::EndDisabled();
    end_card();
}

// Stack multiple LoRA adapters on top of the base model. This is the GUI
// counterpart of `--adapter` on the CLI / the `lora` array in the WebUI.
void draw_adapter_card(AppState& app, bool busy) {
    const Strings& s = tr();
    const float scale = ui_scale();
    const char* model_filter = "Models\0*.gguf;*.safetensors;*.lumina;*.ckpt;*.pt;*.pth\0All files\0*.*\0";

    begin_card("##adapter_card");
    card_heading(s.adapters);
    if (busy) ImGui::BeginDisabled();
    ImGui::TextDisabled("%s", s.adapter_hint);

    // "(add adapter...)" picks an adapter found in the model folder.
    if (!app.lora_files.empty()) {
        std::vector<std::string> storage;
        storage.push_back(std::string("(") + s.add_adapter + "...)");
        for (const auto& file : app.lora_files) {
            const std::string stem = adapter_display_name(file);
            const auto meta_it     = app.adapter_meta.find(stem);
            const char* note       = meta_it != app.adapter_meta.end() && !meta_it->second.note.empty()
                                         ? meta_it->second.note.c_str()
                                         : "未标注用途 / No description";
            storage.push_back(stem + "  ·  " + note);
        }
        std::vector<const char*> names;
        names.reserve(storage.size());
        for (const auto& name : storage) names.push_back(name.c_str());

        int index = app.lora_add_index;
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::Combo("##adapter_list", &index, names.data(), (int) names.size())) {
            if (index > 0) {
                AppState::AdapterSlot slot;
                copy_to_buffer(slot.path, sizeof(slot.path), app.lora_files[index - 1]);
                apply_adapter_template(app, slot.path);
                app.adapters.push_back(slot);
            }
            index = 0;
        }
        app.lora_add_index = index;
    }

    int remove_index = -1;
    for (size_t i = 0; i < app.adapters.size(); ++i) {
        AppState::AdapterSlot& slot = app.adapters[i];
        ImGui::PushID((int) i);
        ImGui::Separator();
        ImGui::Checkbox("##adapter_enabled", &slot.enabled);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.adapter_enabled);
        ImGui::SameLine();
        const auto meta_it = app.adapter_meta.find(adapter_display_name(slot.path));
        const bool has_meta = meta_it != app.adapter_meta.end();
        if (has_meta && !meta_it->second.note.empty()) {
            ImGui::Text("%s %d · %s", s.adapter, (int) i + 1, meta_it->second.note.c_str());
        } else {
            ImGui::Text("%s %d", s.adapter, (int) i + 1);
        }
        if (has_meta && !meta_it->second.trigger.empty() && ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", meta_it->second.trigger.c_str());
        }
        // The action buttons follow the title, but a long adapter note can push
        // them past the card border, so wrap them to a new line when needed.
        const bool can_apply = has_meta && (!meta_it->second.trigger.empty() || meta_it->second.steps > 0);
        const ImGuiStyle& style = ImGui::GetStyle();
        float buttons_w = ImGui::CalcTextSize(s.remove).x + style.FramePadding.x * 2.0f;
        if (can_apply) {
            buttons_w += style.ItemSpacing.x + ImGui::CalcTextSize(s.apply_template).x +
                         style.FramePadding.x * 2.0f;
        }
        ImGui::SameLine();
        if (ImGui::GetContentRegionAvail().x < buttons_w) {
            ImGui::NewLine();
        }
        if (ImGui::Button((std::string(s.remove) + "##adapter_remove").c_str())) {
            remove_index = (int) i;
        }
        if (can_apply) {
            ImGui::SameLine();
            if (ImGui::Button((std::string(s.apply_template) + "##apply_template").c_str())) {
                apply_adapter_template(app, slot.path);
            }
        }
        ImGui::TextDisabled("%s", adapter_display_name(slot.path).c_str());
        const bool was_empty = slot.path[0] == '\0';
        if (path_field("adapter_path", slot.path, sizeof(slot.path), s.browse_model, model_filter, false) && was_empty) {
            apply_adapter_template(app, slot.path);
        }
        field_label(s.adapter_weight);
        set_field_width(-1.0f);
        ImGui::SliderFloat("##adapter_weight", &slot.weight, 0.0f, 2.0f, "%.2f");
        ImGui::PopID();
    }
    if (remove_index >= 0) {
        app.adapters.erase(app.adapters.begin() + remove_index);
    }

    if (ImGui::Button((std::string(s.add_adapter) + "##add_empty").c_str())) {
        app.adapters.push_back(AppState::AdapterSlot());
    }
    if (app.adapters.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", s.no_adapters);
    }

    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_size_card(AppState& app, bool busy) {
    const Strings& s = tr();
    begin_card("##size_card");
    card_heading(s.resolution);
    if (busy) ImGui::BeginDisabled();

    if (ImGui::BeginTable("##size_grid", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        field_label(s.width);
        set_field_width(-1.0f);
        ImGui::InputInt("##width", &app.width, 64, 128);
        app.width = clamp_value(app.width, 64, 4096);
        ImGui::TableSetColumnIndex(1);
        field_label(s.height);
        set_field_width(-1.0f);
        ImGui::InputInt("##height", &app.height, 64, 128);
        app.height = clamp_value(app.height, 64, 4096);
        ImGui::EndTable();
    }

    struct QuickSize { const char* label; int w; int h; };
    const QuickSize quick[] = {
        { "512 x 512", 512, 512 }, { "768 x 768", 768, 768 }, { "1024 x 1024", 1024, 1024 },
        { "1024 x 576", 1024, 576 }, { "1920 x 1080", 1920, 1080 },
    };
    const float button_w = (ImGui::GetContentRegionAvail().x - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f;
    for (int i = 0; i < (int) (sizeof(quick) / sizeof(quick[0])); ++i) {
        if (i % 3 != 0) ImGui::SameLine();
        if (ImGui::Button(quick[i].label, ImVec2(button_w, 0.0f))) {
            app.width  = quick[i].w;
            app.height = quick[i].h;
        }
    }

    // Aspect-ratio presets (the same 11 ratios used for training bucketing).
    // Clicking one keeps the current pixel area and reshapes the canvas.
    struct AspectPreset { const char* label; double rw, rh; };
    static const AspectPreset aspects[] = {
        { "1:1", 1, 1 },   { "4:3", 4, 3 },   { "3:4", 3, 4 },   { "3:2", 3, 2 },
        { "2:3", 2, 3 },   { "16:9", 16, 9 }, { "9:16", 9, 16 }, { "2:1", 2, 1 },
        { "1:2", 1, 2 },   { "5:4", 5, 4 },   { "4:5", 4, 5 },
    };
    ImGui::Spacing();
    const int aspect_cols  = 6;
    const float aspect_btn = (ImGui::GetContentRegionAvail().x - (float) (aspect_cols - 1) * ImGui::GetStyle().ItemSpacing.x) / (float) aspect_cols;
    for (int i = 0; i < (int) (sizeof(aspects) / sizeof(aspects[0])); ++i) {
        if (i % aspect_cols != 0) ImGui::SameLine();
        if (ImGui::Button(aspects[i].label, ImVec2(aspect_btn, 0.0f))) {
            apply_aspect_ratio(app.width, app.height, aspects[i].rw, aspects[i].rh);
        }
    }
    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_sampling_card(AppState& app, bool busy) {
    const Strings& s = tr();
    begin_card("##sampling_card");
    card_heading(s.sampler);
    if (busy) ImGui::BeginDisabled();

    if (ImGui::BeginTable("##sampling_grid", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        field_label(s.steps);
        set_field_width(-1.0f);
        ImGui::InputInt("##steps", &app.steps, 1, 5);
        app.steps = clamp_value(app.steps, 1, 200);
        ImGui::TableSetColumnIndex(1);
        field_label(s.cfg_scale);
        set_field_width(-1.0f);
        ImGui::SliderFloat("##cfg", &app.cfg, 0.0f, 30.0f, "%.1f");

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        field_label(s.seed);
        set_field_width(-1.0f);
        ImGui::InputInt("##seed", &app.seed, 1, 10);
        ImGui::TableSetColumnIndex(1);
        field_label(s.randomize);
        if (ImGui::Button((std::string(s.randomize) + "##seed_button").c_str(), ImVec2(-1.0f, 0.0f))) {
            app.seed = (int) (rand() & 0x7fffffff);
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();
    field_label(s.sampler);
    set_field_width(-1.0f);
    const char* samplers[SAMPLE_METHOD_COUNT];
    for (int i = 0; i < SAMPLE_METHOD_COUNT; ++i) samplers[i] = sample_method_to_str[i];
    ImGui::Combo("##sampler", &app.sampler, samplers, SAMPLE_METHOD_COUNT);

    field_label(s.batch);
    set_field_width(-1.0f);
    ImGui::InputInt("##batch", &app.batch_count, 1, 1);
    app.batch_count = clamp_value(app.batch_count, 1, 8);

    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_preview_panel(AppState& app) {
    const Strings& s = tr();
    ImGui::BeginChild("##gen_preview", ImVec2(0, 0), true);
    ImGui::TextColored(lumina::gui::accent_color(), "%s", s.preview);
    if (!g_preview.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%d x %d", g_preview.width(), g_preview.height());
    }
    ImGui::Separator();

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (!g_preview.empty()) {
        const float fit = std::min(avail.x / (float) g_preview.width(),
                                   avail.y / (float) g_preview.height());
        const ImVec2 size((float) g_preview.width() * fit, (float) g_preview.height() * fit);
        const ImVec2 cursor = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(cursor.x + std::max(0.0f, (avail.x - size.x) * 0.5f),
                                   cursor.y + std::max(0.0f, (avail.y - size.y) * 0.5f)));
        app.preview_fade = damp(app.preview_fade, 1.0f, 7.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, app.preview_fade);
        ImGui::Image(g_preview.texture(), size);
        ImGui::PopStyleVar();
    } else {
        const char* hint = s.preview_hint;
        const float text_w = ImGui::CalcTextSize(hint).x;
        ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + std::max(0.0f, (avail.x - text_w) * 0.5f),
                                   ImGui::GetCursorPosY() + avail.y * 0.42f));
        ImGui::TextDisabled("%s", hint);
    }
    ImGui::EndChild();
}

void draw_generate_tab(AppState& app) {
    const Strings& s = tr();
    bool busy       = false;
    float progress   = 0.0f;
    {
        std::lock_guard<std::mutex> lock(app.mtx);
        busy     = app.busy;
        progress = app.progress;
    }

    const float scale = ui_scale();
    const float total = ImGui::GetContentRegionAvail().x;
    const float left_w = clamp_value(total * 0.44f, 360.0f * scale, 560.0f * scale);

    ImGui::BeginChild("##gen_settings", ImVec2(left_w, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_AlwaysVerticalScrollbar | ImGuiWindowFlags_NoBackground);
    draw_prompt_card(app, busy);
    draw_img2img_card(app, busy);
    draw_model_card(app, busy);
    draw_route_card(app, busy);
    draw_adapter_card(app, busy);
    draw_size_card(app, busy);
    draw_sampling_card(app, busy);

    ImGui::Spacing();
    if (busy) {
        if (ImGui::Button(s.stop_training, ImVec2(-1.0f, 44.0f * scale))) {
            std::lock_guard<std::mutex> lock(g_active_ctx_mtx);
            sd_ctx_t* ctx = g_active_ctx.load();
            if (ctx != nullptr) sd_cancel_generation(ctx, SD_CANCEL_ALL);
        }
    } else {
        if (accent_button(s.generate_image, ImVec2(-1.0f, 44.0f * scale))) {
            if (app.model_path[0] == '\0') {
                app.set_status(s.select_model_first, StatusKind::Info);
            } else {
                start_task(run_generate_task, s.generating);
            }
        }
    }
    if (busy) {
        ImGui::Spacing();
        ImGui::ProgressBar(progress, ImVec2(-1.0f, 8.0f * scale));
        ImGui::TextDisabled("%.0f%%", progress * 100.0f);
    }
    ImGui::EndChild();

    ImGui::SameLine();
    draw_preview_panel(app);
}

void draw_compress_tab(AppState& app) {
    const Strings& s = tr();
    bool busy = false;
    {
        std::lock_guard<std::mutex> lock(app.mtx);
        busy = app.busy;
    }
    const float scale = ui_scale();
    const float total = ImGui::GetContentRegionAvail().x;
    const float left_w = clamp_value(total * 0.46f, 360.0f * scale, 560.0f * scale);

    ImGui::BeginChild("##compress", ImVec2(left_w, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_AlwaysVerticalScrollbar | ImGuiWindowFlags_NoBackground);
    begin_card("##compress_card");
    card_heading(s.compression);
    if (busy) ImGui::BeginDisabled();
    ImGui::TextDisabled("%s", s.input_model);
    ImGui::TextWrapped("%s", app.model_path[0] != '\0' ? app.model_path : s.no_model_selected);
    ImGui::Spacing();
    field_label(s.level);
    set_field_width(-1.0f);
    ImGui::SliderInt("##compress_level", &app.compress_level, 1, 9);
    ImGui::Spacing();
    if (accent_button(s.compress_lumina, ImVec2(-1.0f, 40.0f * scale))) {
        if (app.model_path[0] == '\0') app.set_status(s.select_model_first, StatusKind::Info);
        else start_task(run_compress_task, s.compressing);
    }
    ImGui::Spacing();
    ImGui::TextDisabled("%s", s.model_hint);
    if (busy) ImGui::EndDisabled();
    end_card();
    ImGui::EndChild();

    ImGui::SameLine();
    draw_preview_panel(app);
}

void draw_about_tab(AppState& app) {
    (void) app;
    const Strings& s = tr();
    ImGui::BeginChild("##about", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const ImTextureID about_logo = lumina::gui::about_logo_texture();
    ImFont* title_font = lumina::gui::about_title_font();
    const float logo_size = 72.0f * lumina::gui::ui_scale();
    const float text_top = ImGui::GetCursorPosY();
    if (about_logo != 0) {
        ImGui::Image(about_logo, ImVec2(logo_size, logo_size));
        ImGui::SameLine();
        // Center the two-line title/version block against the square logo.
        const float title_h = title_font != nullptr ? title_font->FontSize : ImGui::GetFontSize();
        const float block_h = title_h + ImGui::GetStyle().ItemSpacing.y + ImGui::GetFontSize();
        ImGui::SetCursorPosY(text_top + std::max(0.0f, (logo_size - block_h) * 0.5f));
    }
    ImGui::BeginGroup();
    if (title_font != nullptr) ImGui::PushFont(title_font);
    ImGui::TextColored(lumina::gui::accent_color(), "Lumina Artist GUI");
    if (title_font != nullptr) ImGui::PopFont();
    ImGui::TextDisabled("%s", sd_version());
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::TextWrapped("%s", s.about_body);
    lumina::gui::draw_about_credits();
    ImGui::EndChild();
}

void draw_root(AppState& app) {
    if (!app.section_initialized) {
        app.section_initialized = true;
        const int want = lumina::gui::requested_tab();
        if (want >= 0) app.section = std::min(want, 2);
    }
    app.content_fade = damp(app.content_fade, 1.0f, 7.0f);
    process_drop(app);

    // Upload a freshly generated image outside of the UI lock.
    {
        std::vector<uint8_t> snapshot;
        int width = 0;
        int height = 0;
        {
            std::lock_guard<std::mutex> lock(app.mtx);
            if (app.image_dirty) {
                app.image_dirty = false;
                snapshot.swap(app.image_rgba);
                width  = app.image_w;
                height = app.image_h;
            }
        }
        if (!snapshot.empty() && width > 0 && height > 0) {
            g_preview.set(width, height, snapshot);
            app.preview_fade = 0.0f;
        }
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Lumina Artist GUI##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoScrollbar);

    // Column 1: navigation sidebar. SameLine() at the end of draw_sidebar().
    draw_sidebar(app);

    // The sidebar may have changed `section` just now. Restart the body fade
    // *before* drawing it, otherwise the new section renders once at full
    // opacity and only then jumps to alpha 0 on the next frame, which reads as
    // a flash on every switch except the very first one.
    if (app.section != app.last_section) {
        app.last_section = app.section;
        app.content_fade = 0.0f;
    }

    // Columns 2 and 3 live inside this content child. The section body fades in
    // whenever the sidebar selection changes.
    ImGui::BeginChild("##content", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const float footer = 40.0f * ui_scale();
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, app.content_fade);
    ImGui::BeginChild("##body", ImVec2(0, -footer), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    switch (app.section) {
        case 1: draw_compress_tab(app); break;
        case 2: draw_about_tab(app); break;
        default: draw_generate_tab(app); break;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    draw_status_bar(app);
    ImGui::EndChild();

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Drag and drop
// ---------------------------------------------------------------------------

void process_drop(AppState& app) {
    std::string path;
    {
        std::lock_guard<std::mutex> lock(app.drop_mtx);
        path.swap(app.pending_drop);
    }
    if (path.empty()) return;

    {
        std::lock_guard<std::mutex> lock(app.mtx);
        if (app.busy) return;
    }

    if (lumina::is_training_config_path(path)) {
        app.set_status(std::string(tr().config_load_failed) + "desktop build uses lumina-train",
                       StatusKind::Error);
        return;
    }
    if (has_model_extension(path)) {
        copy_to_buffer(app.model_path, sizeof(app.model_path), path);
        app.model_index = -1;
        app.update_family();
        app.refresh_auto_lightning();
        app.reset_route_if_mismatch();
        if (app.route == 0) app.apply_route_preset(false);
        app.set_status(file_name(path), StatusKind::Info);
    }
}

}  // namespace

// ===========================================================================
// Entry point
// ===========================================================================

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--self-test") == 0 || std::strcmp(argv[i], "self-test") == 0) {
            attach_parent_console();
            use_executable_directory();
            std::srand((unsigned) std::time(nullptr));
            copy_to_buffer(g_app.models_dir, sizeof(g_app.models_dir), default_models_dir());
            g_app.refresh_assets();
            if (g_app.model_path[0] == '\0' && !g_app.models.empty()) {
                copy_to_buffer(g_app.model_path, sizeof(g_app.model_path), g_app.models.front());
                g_app.model_index = 0;
                g_app.update_family();
                g_app.refresh_auto_lightning();
            }
            const char* model_override = std::getenv("LUMINA_MODEL");
            if (model_override != nullptr && *model_override != '\0') {
                copy_to_buffer(g_app.model_path, sizeof(g_app.model_path), model_override);
                g_app.update_family();
                g_app.refresh_auto_lightning();
            }
            g_app.apply_route_preset(true);
            printf("[route] family=%s route=%d preset=%d native=%d upscaler=%s lightning=%s\n",
                   g_app.family.c_str(), g_app.route, g_app.resolved_preset(),
                   g_app.native_resolution(),
                   g_app.upscaler_available() ? file_name(g_app.upscaler_path).c_str() : "-",
                   g_app.has_lightning() ? file_name(g_app.lightning_file).c_str() : "-");
            lumina::gui::App app;
            app.class_name = "LuminaArtistSelfTest";
            app.title      = "Lumina Artist GUI";
            app.width      = 1280;
            app.height     = 860;
            app.draw       = []() { draw_root(g_app); };
            return lumina::gui::run_self_test(app, 3, true);
        }
    }

    if (argc > 1) {
        return run_console(argc, argv);
    }

    if (HWND console = GetConsoleWindow()) {
        ShowWindow(console, SW_HIDE);
    }
    use_executable_directory();
    std::srand((unsigned) std::time(nullptr));

    copy_to_buffer(g_app.models_dir, sizeof(g_app.models_dir), default_models_dir());
    g_app.refresh_assets();
    if (g_app.model_path[0] == '\0' && !g_app.models.empty()) {
        copy_to_buffer(g_app.model_path, sizeof(g_app.model_path), g_app.models.front());
        g_app.model_index = 0;
        g_app.update_family();
        g_app.refresh_auto_lightning();
    }
    g_app.apply_route_preset(true);
    g_app.set_status(tr().ready);

    lumina::gui::App app;
    app.class_name = "LuminaArtistDesktop";
    app.title      = "Lumina Artist GUI";
    app.width      = 1360;
    app.height     = 880;
    app.draw       = []() { draw_root(g_app); };
    app.on_drop    = [](const std::string& path) {
        std::lock_guard<std::mutex> lock(g_app.drop_mtx);
        g_app.pending_drop = path;
    };
    return lumina::gui::run(app);
}
