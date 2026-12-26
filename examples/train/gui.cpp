// Lumina-Train desktop UI (Dear ImGui + Direct3D 11).
//
// Shares the language, theme and window host modules with lumina-artist so the
// two applications look and behave consistently. LoRA training runs on a
// worker thread; progress and the loss curve are posted back to the UI.
#include "gui.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "common/gui/lumina_gui.h"
#include "common/gui/lumina_i18n.h"
#include "common/gui/lumina_theme.h"
#include "stable-diffusion.h"
#include "training/training.h"

#include "preprocess.h"

#include "imgui.h"

namespace fs = std::filesystem;

using lumina::gui::Strings;
using lumina::gui::ThemeMode;

namespace lumina {
namespace {

using gui::Lang;
using gui::tr;

enum class StatusKind {
    Info,
    Success,
    Error,
};

void copy_to_buffer(char* buffer, size_t size, const std::string& value) {
    if (size == 0) return;
    std::snprintf(buffer, size, "%s", value.c_str());
}

std::string file_name(const std::string& path) {
    return fs::path(path).filename().string();
}

std::string to_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return (char) std::tolower(c); });
    return value;
}

bool has_model_extension(const std::string& path) {
    const std::string ext = to_lower(fs::path(path).extension().string());
    return ext == ".gguf" || ext == ".safetensors" || ext == ".lumina" ||
           ext == ".ckpt" || ext == ".pt" || ext == ".pth";
}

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

std::string exe_directory() {
    char path[MAX_PATH] = { 0 };
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    return fs::path(path).parent_path().string();
}

// Relative ./models next to the executable; the GUI changes its working
// directory to the executable folder at startup. LUMINA_MODELS_DIR overrides it.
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

std::vector<std::string> split_commas(const std::string& value) {
    std::vector<std::string> out;
    std::string current;
    for (char c : value) {
        if (c == ',') {
            if (!current.empty()) out.push_back(current);
            current.clear();
        } else if (!std::isspace((unsigned char) c)) {
            current.push_back(c);
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

template <typename T>
T clamp_value(T value, T low, T high) {
    return std::max(low, std::min(high, value));
}

void open_in_explorer(const std::string& path) {
    if (path.empty()) return;
    std::error_code ec;
    if (fs::exists(fs::u8path(path), ec)) {
        ShellExecuteA(nullptr, "open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

// ===========================================================================
// State
// ===========================================================================

struct TrainState {
    char model_path[1024]  = "";
    char vae_path[1024]    = "";
    char dataset_path[1024] = "D:\\A-Dataset";
    char output_dir[1024]  = "";
    char output_name[256]  = "lumina_lora";
    char target_modules[1024] = "to_q,to_k,to_v,to_out.0,proj_in,proj_out,ff.net.0.proj,ff.net.2";
    char caption_extension[32] = ".txt";
    char models_dir[1024]  = "";

    // training preset (0 auto, 1 sd15, 2 sdxl, 3 custom)
    int preset = 0;
    std::string family = "sd15";
    std::vector<std::string> models;
    int model_index = -1;

    // navigation sidebar (0 train, 1 dataset, 2 config, 3 about)
    int section = 0;
    bool sidebar_collapsed   = false;
    bool section_initialized = false;
    // small UI animations
    float content_fade = 0.0f;
    int last_section   = -1;

    int precision   = (int) TrainPrecision::FP16;
    int threads     = 0;
    int rank        = 16;
    float alpha     = 16.0f;
    float lr        = 1e-4f;
    int max_steps   = 2000;
    int batch       = 1;
    int accum       = 1;
    int resolution  = 512;
    int seed        = 42;
    int save_every  = 500;
    int log_every   = 10;
    float weight_decay = 0.01f;
    float offset_noise = 0.0f;
    float min_snr_gamma = 0.0f;
    int lumina_level   = 6;
    bool compress_ckpt = true;
    bool bucketing     = true;
    bool export_adapter = true;
    bool merge_with_base = false;
    char merged_output_name[256] = "lumina_merged";
    double last_models_refresh = -10.0;
    bool model_combo_open = false;

    std::atomic<bool> cancel{ false };
    bool preprocessing = false;

    std::mutex mtx;
    bool busy = false;
    std::string status;
    StatusKind status_kind = StatusKind::Info;
    float progress   = 0.0f;
    int step         = 0;
    int total_steps  = 0;
    float loss       = 0.0f;
    double speed     = 0.0;
    std::string checkpoint;
    std::string merged_model;
    std::vector<float> loss_history;

    std::vector<DatasetSampleInfo> samples;
    bool scanning = false;
    std::string dataset_message;

    std::mutex drop_mtx;
    std::string pending_drop;

    TrainPrecision precision_enum() const {
        switch (precision) {
            case (int) TrainPrecision::FP32: return TrainPrecision::FP32;
            case (int) TrainPrecision::INT8: return TrainPrecision::INT8;
            case (int) TrainPrecision::INT4: return TrainPrecision::INT4;
            default: return TrainPrecision::FP16;
        }
    }

    int resolved_preset() const {
        switch (preset) {
            case 1: return 0;
            case 2: return 1;
            case 0: return family == "sdxl" ? 1 : 0;
            default: return -1;
        }
    }

    void update_family() {
        const std::string name = to_lower(file_name(model_path));
        const bool xl = name.find("sdxl") != std::string::npos ||
                        name.find("xl") != std::string::npos;
        family = xl ? "sdxl" : "sd15";
    }

    void apply_preset() {
        const int index = resolved_preset();
        if (index < 0) return;
        struct Preset { int resolution; int rank; float alpha; float lr; int steps; };
        static const Preset presets[2] = {
            { 512, 16, 16.0f, 1e-4f, 2000 },   // sd15
            { 1024, 32, 32.0f, 1e-4f, 2000 },  // sdxl
        };
        resolution = presets[index].resolution;
        rank       = presets[index].rank;
        alpha      = presets[index].alpha;
        lr         = presets[index].lr;
        max_steps  = presets[index].steps;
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
        update_family();
    }

    // Re-scan the model directory occasionally so new checkpoints show up
    // without a manual refresh. Skipped while the combo popup is open.
    void maybe_refresh_models(bool popup_open) {
        if (popup_open) return;
        const double now = ImGui::GetTime();
        if (now - last_models_refresh < 1.5) return;
        last_models_refresh = now;
        refresh_models();
    }

    TrainingConfig to_config() const {
        TrainingConfig config;
        config.model_path          = model_path;
        config.vae_path            = vae_path;
        config.dataset_dir         = dataset_path;
        config.output_dir          = output_dir;
        config.output_name         = output_name;
        config.precision           = precision_enum();
        config.num_threads         = threads;
        config.lora_rank           = rank;
        config.lora_alpha          = alpha;
        config.learning_rate       = lr;
        config.max_steps           = max_steps;
        config.batch_size          = batch;
        config.gradient_accumulation = accum;
        config.resolution          = resolution;
        config.seed                = seed;
        config.save_every_steps    = save_every;
        config.log_every_steps     = log_every;
        config.weight_decay        = weight_decay;
        config.offset_noise        = offset_noise;
        config.min_snr_gamma       = min_snr_gamma;
        config.compress_checkpoint = compress_ckpt;
        config.lumina_level        = lumina_level;
        config.enable_bucketing    = bucketing;
        config.export_adapter      = export_adapter;
        config.merge_with_base     = merge_with_base;
        config.merged_output_name  = merged_output_name;
        config.caption_extension   = caption_extension;
        config.target_modules      = split_commas(target_modules);
        return config;
    }

    void apply_config(const TrainingConfig& config) {
        copy_to_buffer(model_path, sizeof(model_path), config.model_path);
        copy_to_buffer(vae_path, sizeof(vae_path), config.vae_path);
        copy_to_buffer(dataset_path, sizeof(dataset_path), config.dataset_dir);
        copy_to_buffer(output_dir, sizeof(output_dir), config.output_dir);
        copy_to_buffer(output_name, sizeof(output_name), config.output_name);
        copy_to_buffer(caption_extension, sizeof(caption_extension), config.caption_extension);
        std::string modules;
        for (size_t i = 0; i < config.target_modules.size(); ++i) {
            if (i > 0) modules += ",";
            modules += config.target_modules[i];
        }
        copy_to_buffer(target_modules, sizeof(target_modules), modules);

        precision      = (int) config.precision;
        threads        = config.num_threads;
        rank           = config.lora_rank;
        alpha          = config.lora_alpha;
        lr             = config.learning_rate;
        max_steps      = config.max_steps;
        batch          = config.batch_size;
        accum          = config.gradient_accumulation;
        resolution     = config.resolution;
        seed           = config.seed;
        save_every     = config.save_every_steps;
        log_every      = config.log_every_steps;
        weight_decay   = config.weight_decay;
        offset_noise   = config.offset_noise;
        min_snr_gamma  = config.min_snr_gamma;
        lumina_level   = config.lumina_level;
        compress_ckpt  = config.compress_checkpoint;
        bucketing      = config.enable_bucketing;
        export_adapter = config.export_adapter;
        merge_with_base = config.merge_with_base;
        copy_to_buffer(merged_output_name, sizeof(merged_output_name), config.merged_output_name);
        preset         = 3;  // imported configs are treated as custom
        update_family();
    }

    void set_status(const std::string& message, StatusKind kind = StatusKind::Info) {
        std::lock_guard<std::mutex> lock(mtx);
        status      = message;
        status_kind = kind;
    }
};

TrainState g_state;

// ===========================================================================
// Worker tasks
// ===========================================================================

void finish_task() {
    std::lock_guard<std::mutex> lock(g_state.mtx);
    g_state.busy          = false;
    g_state.preprocessing = false;
}

void run_preprocess_task() {
    TrainState& app = g_state;
    const TrainingConfig config = app.to_config();

    {
        std::lock_guard<std::mutex> lock(app.mtx);
        app.progress = 0.0f;
        app.status   = tr().preprocessing;
        app.status_kind = StatusKind::Info;
    }

    PreprocessResult result = preprocess_dataset(config, [&app](const PreprocessProgress& progress) {
        if (app.cancel.load()) return false;
        std::lock_guard<std::mutex> lock(app.mtx);
        if (progress.total > 0) {
            app.progress = (float) progress.done / (float) progress.total;
        }
        return true;
    });

    if (result.ok) {
        app.set_status(std::string(tr().preprocess_done) + std::to_string(result.processed) + "/" +
                           std::to_string(result.total),
                       StatusKind::Success);
    } else if (app.cancel.load()) {
        app.set_status(tr().training_cancelled, StatusKind::Info);
    } else {
        app.set_status(std::string(tr().preprocess_failed) + result.error, StatusKind::Error);
    }
    finish_task();
}

void start_preprocess_task() {
    {
        std::lock_guard<std::mutex> lock(g_state.mtx);
        if (g_state.busy) {
            g_state.status      = tr().busy;
            g_state.status_kind = StatusKind::Info;
            return;
        }
        g_state.busy          = true;
        g_state.preprocessing = true;
        g_state.cancel        = false;
        g_state.progress      = 0.0f;
    }
    std::thread(run_preprocess_task).detach();
}

void run_train_task() {
    TrainState& app = g_state;
    const TrainingConfig config = app.to_config();

    {
        std::lock_guard<std::mutex> lock(app.mtx);
        app.loss_history.clear();
        app.progress = 0.0f;
        app.step = 0;
        app.loss = 0.0f;
        app.speed = 0.0;
        app.checkpoint.clear();
        app.merged_model.clear();
    }

    TrainingResult result = train_lora(config, [&app](const TrainingProgress& progress) {
        if (app.cancel.load()) return false;
        std::lock_guard<std::mutex> lock(app.mtx);
        if (progress.total_steps > 0) {
            app.progress = (float) progress.step / (float) progress.total_steps;
        }
        app.step        = progress.step;
        app.total_steps = progress.total_steps;
        app.loss        = progress.loss;
        app.speed       = progress.steps_per_second;
        if (progress.phase == "training") {
            if (app.loss_history.size() >= 4096) {
                app.loss_history.erase(app.loss_history.begin());
            }
            app.loss_history.push_back(progress.loss);
        }
        return true;
    });

    if (result.ok) {
        std::lock_guard<std::mutex> lock(app.mtx);
        app.checkpoint = result.final_checkpoint;
        app.merged_model = result.merged_model;
        std::string detail = result.final_checkpoint;
        if (!result.merged_model.empty()) {
            if (!detail.empty()) detail += "  |  ";
            detail += std::string(tr().merged_ready) + result.merged_model;
        }
        app.status     = std::string(tr().training_finished) + "  " + detail;
        app.status_kind = StatusKind::Success;
    } else if (app.cancel.load()) {
        app.set_status(tr().training_cancelled, StatusKind::Info);
    } else {
        app.set_status(std::string(tr().training_failed) + ": " + result.error, StatusKind::Error);
    }
    finish_task();
}

void run_scan_task() {
    TrainState& app = g_state;
    std::string error;
    const std::string dir = app.dataset_path;
    const std::string ext = app.caption_extension;
    std::vector<DatasetSampleInfo> samples = scan_dataset(dir, ext, &error);

    {
        std::lock_guard<std::mutex> lock(app.mtx);
        app.samples = std::move(samples);
        if (app.samples.empty()) {
            app.dataset_message = error.empty() ? tr().dataset_empty : error;
        } else {
            app.dataset_message = std::to_string(app.samples.size()) + " " + tr().samples_found;
        }
        app.scanning = false;
    }
}

void start_task(void (*fn)()) {
    {
        std::lock_guard<std::mutex> lock(g_state.mtx);
        if (g_state.busy) {
            g_state.status      = tr().busy;
            g_state.status_kind = StatusKind::Info;
            return;
        }
        g_state.busy   = true;
        g_state.cancel = false;
    }
    std::thread(fn).detach();
}

// ===========================================================================
// UI
// ===========================================================================

void begin_card(const char* id) {
    const ImVec4 bg = gui::is_dark(gui::theme_mode())
                          ? ImVec4(0.106f, 0.122f, 0.153f, 1.0f)
                          : ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
    ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY);
}

void card_heading(const char* title) {
    ImGui::TextColored(gui::accent_color(), "%s", title);
    ImGui::Spacing();
}

void end_card() {
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();
}

// Left navigation column; mirrors the artist sidebar (brand + collapse toggle,
// vector-icon entries, language/theme selectors pinned to the bottom).
void draw_sidebar() {
    const Strings& s = tr();
    const float scale = gui::ui_scale();
    const bool collapsed = g_state.sidebar_collapsed;
    const ImVec4 accent = gui::accent_color();

    const float target_w = gui::sidebar_width(collapsed);
    const float width_now = gui::animate_value(ImGui::GetID("##sidebar_w"), target_w, 13.0f, target_w);
    ImGui::BeginChild("##sidebar", ImVec2(width_now, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);

    const float toggle = 26.0f * scale;
    if (collapsed) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetWindowWidth() - toggle) * 0.5f);
        if (gui::collapse_button(true, toggle)) g_state.sidebar_collapsed = false;
        ImGui::Spacing();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetWindowWidth() - ImGui::CalcTextSize("LT").x) * 0.5f);
        ImGui::TextColored(accent, "LT");
    } else {
        ImGui::BeginGroup();
        ImGui::TextColored(accent, "Lumina Artist Train");
        ImGui::TextDisabled("%s", sd_version());
        ImGui::EndGroup();
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - toggle - ImGui::GetStyle().WindowPadding.x);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4.0f * scale);
        if (gui::collapse_button(false, toggle)) g_state.sidebar_collapsed = true;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (gui::nav_item(s.tab_train, gui::NavIcon::Sparkle, g_state.section == 0, collapsed)) g_state.section = 0;
    if (gui::nav_item(s.tab_dataset, gui::NavIcon::Layers, g_state.section == 1, collapsed)) g_state.section = 1;
    if (gui::nav_item(s.tab_config, gui::NavIcon::Sliders, g_state.section == 2, collapsed)) g_state.section = 2;
    if (gui::nav_item(s.tab_about, gui::NavIcon::Info, g_state.section == 3, collapsed)) g_state.section = 3;

    // Include both labels and both combos in the reserved height so the last
    // row is not pushed below the child.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float controls_h = collapsed
                                 ? 2.0f * ImGui::GetFrameHeightWithSpacing() - style.ItemSpacing.y
                                 : 2.0f * ImGui::GetTextLineHeightWithSpacing() +
                                       2.0f * ImGui::GetFrameHeightWithSpacing() - style.ItemSpacing.y;
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - controls_h - style.WindowPadding.y);

    const Lang langs[] = { Lang::English, Lang::Chinese };
    const char* theme_items[] = { s.theme_system, s.theme_light, s.theme_dark };
    if (collapsed) {
        int lang_index = gui::current_lang() == Lang::Chinese ? 1 : 0;
        if (ImGui::Button(lang_index == 1 ? "\xE4\xB8\xAD" : "EN", ImVec2(-1.0f, 0.0f))) {
            gui::set_ui_lang(langs[1 - lang_index]);
        }
        static const char* codes[3] = { "S", "L", "D" };
        int theme_index = (int) gui::theme_mode();
        if (ImGui::Button(codes[theme_index], ImVec2(-1.0f, 0.0f))) {
            gui::set_theme_mode((ThemeMode) ((theme_index + 1) % 3));
        }
    } else {
        int lang_index = gui::current_lang() == Lang::Chinese ? 1 : 0;
        ImGui::TextDisabled("%s", s.language);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::Combo("##language", &lang_index, [](void*, int idx, const char** out) {
                *out = gui::lang_display_name(idx == 1 ? Lang::Chinese : Lang::English);
                return true;
            }, nullptr, 2)) {
            gui::set_ui_lang(langs[lang_index]);
        }
        ImGui::TextDisabled("%s", s.theme);
        int theme_index = (int) gui::theme_mode();
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::Combo("##theme", &theme_index, theme_items, 3)) {
            gui::set_theme_mode((ThemeMode) theme_index);
        }
    }

    ImGui::EndChild();
    ImGui::SameLine();
}

void draw_status_bar() {
    bool busy = false;
    bool preprocessing = false;
    float progress = 0.0f;
    std::string status;
    StatusKind kind = StatusKind::Info;
    std::string checkpoint;
    std::string merged;
    {
        std::lock_guard<std::mutex> lock(g_state.mtx);
        busy          = g_state.busy;
        preprocessing = g_state.preprocessing;
        progress      = g_state.progress;
        status        = g_state.status;
        kind          = g_state.status_kind;
        checkpoint    = g_state.checkpoint;
        merged        = g_state.merged_model;
    }

    ImGui::BeginChild("##status", ImVec2(0, 0), true, ImGuiWindowFlags_NoScrollbar);
    if (busy) {
        ImGui::TextColored(gui::accent_color(), "%s",
                           preprocessing ? tr().preprocessing : tr().training_running);
        if (preprocessing && progress > 0.0f) {
            ImGui::SameLine();
            ImGui::ProgressBar(progress, ImVec2(180.0f * gui::ui_scale(), 0.0f));
        }
    } else {
        const ImVec4 color = kind == StatusKind::Error   ? ImVec4(0.93f, 0.44f, 0.42f, 1.0f)
                             : kind == StatusKind::Success ? ImVec4(0.30f, 0.78f, 0.52f, 1.0f)
                                                           : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
        ImGui::TextColored(color, "%s", status.empty() ? tr().ready : status.c_str());
    }
    if (!merged.empty()) {
        ImGui::SameLine(ImGui::GetWindowWidth() - 320.0f * gui::ui_scale());
        ImGui::TextDisabled("%s", file_name(merged).c_str());
    } else if (!checkpoint.empty()) {
        ImGui::SameLine(ImGui::GetWindowWidth() - 260.0f * gui::ui_scale());
        ImGui::TextDisabled("%s", file_name(checkpoint).c_str());
    }
    ImGui::EndChild();
}

void draw_model_card(bool busy) {
    const Strings& s = tr();
    const char* filter = "Models\0*.gguf;*.safetensors;*.lumina;*.ckpt;*.pt;*.pth\0All files\0*.*\0";

    begin_card("##train_model_card");
    card_heading(s.model);
    if (busy) ImGui::BeginDisabled();

    bool changed = gui::path_field("model", g_state.model_path, sizeof(g_state.model_path),
                                   s.browse_model, filter, false);
    ImGui::TextDisabled("%s", s.model_hint);
    {
        g_state.maybe_refresh_models(g_state.model_combo_open);

        std::vector<std::string> storage;
        storage.reserve(g_state.models.size() + 1);
        for (const auto& m : g_state.models) storage.push_back(file_name(m));
        // Keep a manually chosen path (outside the scanned folder) visible at the
        // top so auto-refresh never makes the combo look like it reset.
        const bool custom_current = g_state.model_index < 0 && g_state.model_path[0] != '\0';
        if (custom_current) storage.insert(storage.begin(), file_name(g_state.model_path));
        if (storage.empty()) storage.push_back(s.no_model_selected);

        std::vector<const char*> names;
        names.reserve(storage.size());
        for (const auto& name : storage) names.push_back(name.c_str());

        int index = g_state.model_index >= 0 ? g_state.model_index : 0;
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::Combo("##model_list", &index, names.data(), (int) names.size())) {
            const int picked = custom_current ? index - 1 : index;
            if (picked >= 0 && picked < (int) g_state.models.size()) {
                g_state.model_index = picked;
                copy_to_buffer(g_state.model_path, sizeof(g_state.model_path), g_state.models[picked]);
                changed = true;
            }
        }
        g_state.model_combo_open = ImGui::IsItemActive();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s", g_state.models_dir, s.auto_refresh_hint);
    }

    if (changed) {
        g_state.model_index = -1;
        g_state.update_family();
        if (g_state.preset == 0) g_state.apply_preset();
    }

    ImGui::Spacing();
    ImGui::TextDisabled("%s: %s", s.model_family, g_state.family == "sdxl" ? "SDXL" : "SD1.5");
    ImGui::SameLine();
    ImGui::TextDisabled("· %s", s.auto_refresh_hint);

    if (ImGui::CollapsingHeader(s.models_folder)) {
        if (gui::path_field("models_dir", g_state.models_dir, sizeof(g_state.models_dir),
                            s.browse_folder, nullptr, true)) {
            g_state.refresh_models();
        }
    }

    if (ImGui::CollapsingHeader(s.vae_optional)) {
        gui::path_field("vae", g_state.vae_path, sizeof(g_state.vae_path), s.browse_model, filter, false);
    }
    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_preset_card(bool busy) {
    const Strings& s = tr();
    begin_card("##train_preset_card");
    card_heading(s.preset);
    if (busy) ImGui::BeginDisabled();

    const char* labels[4] = { s.route_auto, s.route_sd15, s.route_sdxl, s.route_custom };
    for (int i = 0; i < 4; ++i) {
        if (ImGui::Selectable(labels[i], g_state.preset == i)) {
            g_state.preset = i;
            if (i != 3) g_state.apply_preset();
        }
    }

    ImGui::Spacing();
    ImGui::TextDisabled("%s %d · LoRA %d / %.0f · lr %.1e · %s %d",
                        s.resolution, g_state.resolution,
                        g_state.rank, g_state.alpha, g_state.lr,
                        s.max_steps, g_state.max_steps);
    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_data_card(bool busy) {
    const Strings& s = tr();
    begin_card("##train_data_card");
    card_heading(s.dataset_folder);
    if (busy) ImGui::BeginDisabled();

    gui::path_field("dataset", g_state.dataset_path, sizeof(g_state.dataset_path), s.browse_folder, nullptr, true);

    const float scale = gui::ui_scale();
    const bool can_preprocess = !busy && g_state.model_path[0] != '\0' && g_state.dataset_path[0] != '\0';
    if (gui::accent_button(s.preprocess_cache, ImVec2(200.0f * scale, 0.0f), can_preprocess)) {
        start_preprocess_task();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.preprocess_hint);

    ImGui::TextDisabled("%s", s.output_folder);
    gui::path_field("output", g_state.output_dir, sizeof(g_state.output_dir), s.browse_folder, nullptr, true);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##output_name", s.output_name, g_state.output_name, sizeof(g_state.output_name));

    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_params_card(bool busy) {
    const Strings& s = tr();
    const float scale = gui::ui_scale();
    begin_card("##train_params_card");
    card_heading(s.training_params);
    if (busy) ImGui::BeginDisabled();

    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const char* precisions[] = { "fp32", "fp16", "int8", "int4" };

    ImGui::BeginGroup();
    gui::field_label(s.precision);
    gui::set_field_width(half);
    ImGui::Combo("##precision", &g_state.precision, precisions, IM_ARRAYSIZE(precisions));
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    gui::field_label(s.cpu_threads);
    gui::set_field_width(half);
    ImGui::InputInt("##threads", &g_state.threads, 1, 4);
    g_state.threads = clamp_value(g_state.threads, 0, 256);
    ImGui::EndGroup();

    ImGui::BeginGroup();
    gui::field_label(s.lora_rank);
    gui::set_field_width(half);
    ImGui::InputInt("##rank", &g_state.rank, 4, 16);
    g_state.rank = clamp_value(g_state.rank, 1, 512);
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    gui::field_label(s.lora_alpha);
    gui::set_field_width(half);
    ImGui::InputFloat("##alpha", &g_state.alpha, 1.0f, 8.0f, "%.1f");
    ImGui::EndGroup();

    ImGui::BeginGroup();
    gui::field_label(s.learning_rate);
    gui::set_field_width(half);
    ImGui::InputFloat("##lr", &g_state.lr, 0.00001f, 0.0001f, "%.6f");
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    gui::field_label(s.max_steps);
    gui::set_field_width(half);
    ImGui::InputInt("##max_steps", &g_state.max_steps, 50, 500);
    g_state.max_steps = clamp_value(g_state.max_steps, 1, 1000000);
    ImGui::EndGroup();

    ImGui::BeginGroup();
    gui::field_label(s.batch_size);
    gui::set_field_width(half);
    ImGui::InputInt("##batch", &g_state.batch, 1, 2);
    g_state.batch = clamp_value(g_state.batch, 1, 64);
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    gui::field_label(s.gradient_accumulation);
    gui::set_field_width(half);
    ImGui::InputInt("##accum", &g_state.accum, 1, 2);
    g_state.accum = clamp_value(g_state.accum, 1, 256);
    ImGui::EndGroup();

    ImGui::BeginGroup();
    gui::field_label(s.resolution);
    gui::set_field_width(half);
    ImGui::InputInt("##resolution", &g_state.resolution, 64, 128);
    g_state.resolution = clamp_value(g_state.resolution, 64, 4096);
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    gui::field_label(s.seed);
    gui::set_field_width(half);
    ImGui::InputInt("##seed", &g_state.seed, 1, 10);
    ImGui::EndGroup();

    ImGui::BeginGroup();
    gui::field_label(s.save_every);
    gui::set_field_width(half);
    ImGui::InputInt("##save_every", &g_state.save_every, 50, 100);
    g_state.save_every = clamp_value(g_state.save_every, 1, 1000000);
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    gui::field_label(s.log_every);
    gui::set_field_width(half);
    ImGui::InputInt("##log_every", &g_state.log_every, 1, 10);
    g_state.log_every = clamp_value(g_state.log_every, 1, 1000000);
    ImGui::EndGroup();

    ImGui::BeginGroup();
    gui::field_label(s.weight_decay);
    gui::set_field_width(half);
    ImGui::InputFloat("##weight_decay", &g_state.weight_decay, 0.001f, 0.01f, "%.4f");
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    gui::field_label("Lumina level (1-9)");
    gui::set_field_width(half);
    ImGui::InputInt("##lumina_level", &g_state.lumina_level, 1, 2);
    g_state.lumina_level = clamp_value(g_state.lumina_level, 1, 9);
    ImGui::EndGroup();

    // High-resolution training aids (see docs/training.md). 0 disables each.
    ImGui::BeginGroup();
    gui::field_label("Noise offset (high-res, 0.1)");
    gui::set_field_width(half);
    ImGui::InputFloat("##offset_noise", &g_state.offset_noise, 0.01f, 0.05f, "%.3f");
    g_state.offset_noise = clamp_value(g_state.offset_noise, 0.0f, 1.0f);
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    gui::field_label("Min-SNR gamma (high-res, 5)");
    gui::set_field_width(half);
    ImGui::InputFloat("##min_snr_gamma", &g_state.min_snr_gamma, 0.5f, 1.0f, "%.2f");
    g_state.min_snr_gamma = clamp_value(g_state.min_snr_gamma, 0.0f, 100.0f);
    ImGui::EndGroup();

    gui::field_label(s.caption_extension);
    gui::set_field_width(-1.0f);
    ImGui::InputText("##caption_ext", g_state.caption_extension, sizeof(g_state.caption_extension));

    ImGui::Spacing();
    ImGui::Checkbox(s.compress_checkpoints, &g_state.compress_ckpt);
    ImGui::SameLine();
    ImGui::Checkbox(s.enable_bucketing, &g_state.bucketing);

    ImGui::Spacing();
    ImGui::SeparatorText(s.export_options);
    ImGui::Checkbox(s.export_adapter, &g_state.export_adapter);
    ImGui::Checkbox(s.merge_with_base, &g_state.merge_with_base);
    if (g_state.merge_with_base) {
        gui::field_label(s.merged_name);
        gui::set_field_width(-1.0f);
        ImGui::InputText("##merged_name", g_state.merged_output_name, sizeof(g_state.merged_output_name));
    }

    ImGui::Spacing();
    ImGui::TextDisabled("%s", s.target_modules);
    ImGui::InputTextMultiline("##targets", g_state.target_modules, sizeof(g_state.target_modules),
                              ImVec2(-1.0f, 54.0f * scale));

    if (busy) ImGui::EndDisabled();
    end_card();
}

void draw_progress_panel(bool busy) {
    const Strings& s = tr();
    const float scale = gui::ui_scale();

    float progress = 0.0f;
    int step = 0;
    int total = 0;
    float loss = 0.0f;
    double speed = 0.0;
    std::vector<float> history;
    {
        std::lock_guard<std::mutex> lock(g_state.mtx);
        progress = g_state.progress;
        step     = g_state.step;
        total    = g_state.total_steps;
        loss     = g_state.loss;
        speed    = g_state.speed;
        history  = g_state.loss_history;
    }

    ImGui::BeginChild("##train_progress", ImVec2(0, 0), true);
    ImGui::TextColored(gui::accent_color(), "%s", busy ? s.training_running : s.training);
    ImGui::ProgressBar(progress, ImVec2(-1.0f, 22.0f * scale));

    if (ImGui::BeginTable("##stats", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::TextDisabled("%s", s.step_of);
        ImGui::Text("%d / %d", step, total);
        ImGui::TableSetColumnIndex(1);
        ImGui::TextDisabled("%s", s.loss);
        ImGui::Text("%.5f", loss);
        ImGui::TableSetColumnIndex(2);
        ImGui::TextDisabled("%s", s.speed);
        ImGui::Text("%.2f it/s", speed);
        ImGui::EndTable();
    }

    ImGui::Spacing();
    const ImVec2 plot_size(-1.0f, std::max(120.0f * scale, ImGui::GetContentRegionAvail().y - 8.0f));
    if (!history.empty()) {
        ImGui::PlotLines("##loss", history.data(), (int) history.size(), 0, nullptr,
                         FLT_MAX, FLT_MAX, plot_size);
    } else {
        ImGui::BeginChild("##no_loss", plot_size, true);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 40.0f * scale);
        ImGui::TextDisabled("%s", s.preview_hint);
        ImGui::EndChild();
    }
    ImGui::EndChild();
}

void draw_train_tab() {
    const Strings& s = tr();
    bool busy = false;
    {
        std::lock_guard<std::mutex> lock(g_state.mtx);
        busy = g_state.busy;
    }
    const float scale = gui::ui_scale();
    const float total = ImGui::GetContentRegionAvail().x;
    const float left_w = clamp_value(total * 0.54f, 440.0f * scale, 680.0f * scale);

    ImGui::BeginChild("##train_settings", ImVec2(left_w, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_AlwaysVerticalScrollbar | ImGuiWindowFlags_NoBackground);
    draw_model_card(busy);
    draw_preset_card(busy);
    draw_data_card(busy);
    draw_params_card(busy);

    ImGui::Spacing();
    if (busy) {
        if (gui::accent_button(s.stop_training, ImVec2(-1.0f, 44.0f * scale))) {
            g_state.cancel.store(true);
        }
    } else {
        const bool enabled = g_state.model_path[0] != '\0' && g_state.dataset_path[0] != '\0';
        if (gui::accent_button(s.start_training, ImVec2(-1.0f, 44.0f * scale), enabled)) {
            start_task(run_train_task);
        }
        if (!enabled) ImGui::TextDisabled("%s", s.select_model_first);
    }
    ImGui::EndChild();

    ImGui::SameLine();
    draw_progress_panel(busy);
}

void draw_dataset_tab() {
    const Strings& s = tr();
    const float scale = gui::ui_scale();
    bool scanning = false;
    std::string message;
    int sample_count = 0;
    {
        std::lock_guard<std::mutex> lock(g_state.mtx);
        scanning     = g_state.scanning;
        message      = g_state.dataset_message;
        sample_count = (int) g_state.samples.size();
    }

    ImGui::BeginChild("##dataset", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImGui::SeparatorText(s.dataset_tools);
    gui::path_field("dataset_tab", g_state.dataset_path, sizeof(g_state.dataset_path),
                    s.browse_folder, nullptr, true);
    gui::field_label(s.caption_extension);
    gui::set_field_width(160.0f * scale);
    ImGui::InputText("##caption_ext_tab", g_state.caption_extension, sizeof(g_state.caption_extension));
    ImGui::SameLine();
    if (gui::accent_button(s.scan_dataset, ImVec2(180.0f * scale, 0.0f), !scanning)) {
        {
            std::lock_guard<std::mutex> lock(g_state.mtx);
            g_state.scanning = true;
            g_state.dataset_message = tr().scanning;
        }
        std::thread(run_scan_task).detach();
    }
    ImGui::SameLine();
    if (ImGui::Button(s.open_dataset_folder, ImVec2(200.0f * scale, 0.0f))) {
        open_in_explorer(g_state.dataset_path);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", message.empty() ? tr().ready : message.c_str());

    ImGui::Spacing();
    const bool can_preprocess = !scanning && g_state.model_path[0] != '\0' && g_state.dataset_path[0] != '\0';
    if (gui::accent_button(s.preprocess_cache, ImVec2(200.0f * scale, 0.0f), can_preprocess)) {
        start_preprocess_task();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.preprocess_hint);

    ImGui::Spacing();
    if (ImGui::BeginTable("##samples", 3,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                          ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupColumn(s.column_image, ImGuiTableColumnFlags_WidthStretch, 0.45f);
        ImGui::TableSetupColumn(s.column_size, ImGuiTableColumnFlags_WidthFixed, 90.0f * scale);
        ImGui::TableSetupColumn(s.column_caption, ImGuiTableColumnFlags_WidthStretch, 0.55f);
        ImGui::TableHeadersRow();

        std::lock_guard<std::mutex> lock(g_state.mtx);
        for (const auto& sample : g_state.samples) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(file_name(sample.image_path).c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%dx%d", sample.width, sample.height);
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(sample.caption.c_str());
        }
        ImGui::EndTable();
    }
    if (sample_count == 0 && !scanning) {
        ImGui::TextDisabled("%s", s.dataset_empty);
    }
    ImGui::EndChild();
}

void draw_config_tab() {
    const Strings& s = tr();
    const float scale = gui::ui_scale();
    ImGui::BeginChild("##config", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImGui::SeparatorText(s.config);

    if (ImGui::Button(s.import_config, ImVec2(200.0f * scale, 34.0f * scale))) {
        const std::string path = gui::open_file_dialog(s.import_config,
            "Training config\0*.ini;*.conf;*.cfg;*.txt;*.lumina-train\0All files\0*.*\0");
        if (!path.empty()) {
            TrainingConfig config;
            std::string error;
            if (load_training_config(path, config, &error)) {
                g_state.apply_config(config);
                g_state.set_status(std::string(s.config_loaded) + path, StatusKind::Success);
            } else {
                g_state.set_status(std::string(s.config_load_failed) + error, StatusKind::Error);
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(s.export_config, ImVec2(200.0f * scale, 34.0f * scale))) {
        const std::string path = gui::save_file_dialog(s.export_config,
            "Training config\0*.ini\0All files\0*.*\0", "ini");
        if (!path.empty()) {
            std::string error;
            if (save_training_config(g_state.to_config(), path, &error)) {
                g_state.set_status(std::string(s.config_saved) + path, StatusKind::Success);
            } else {
                g_state.set_status(std::string(s.config_save_failed) + error, StatusKind::Error);
            }
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("%s", s.dataset_folder);
    ImGui::TextWrapped("%s", g_state.dataset_path);
    ImGui::TextDisabled("%s", s.output_folder);
    ImGui::TextWrapped("%s", g_state.output_dir[0] != '\0' ? g_state.output_dir : "(current directory)");
    ImGui::EndChild();
}

void draw_about_tab() {
    const Strings& s = tr();
    ImGui::BeginChild("##about", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const ImTextureID about_logo = gui::about_logo_texture();
    ImFont* title_font = gui::about_title_font();
    const float logo_size = 72.0f * gui::ui_scale();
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
    ImGui::TextColored(gui::accent_color(), "Lumina Artist Train");
    if (title_font != nullptr) ImGui::PopFont();
    ImGui::TextDisabled("%s", sd_version());
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::TextWrapped("%s", s.about_body);
    gui::draw_about_credits();
    ImGui::EndChild();
}

void process_drop();

void draw_root() {
    if (!g_state.section_initialized) {
        g_state.section_initialized = true;
        const int want = gui::requested_tab();
        if (want >= 0) g_state.section = std::min(want, 3);
    }
    g_state.content_fade = gui::damp(g_state.content_fade, 1.0f, 7.0f);
    process_drop();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Lumina Artist Train##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoScrollbar);

    draw_sidebar();

    // The sidebar may have changed `section` just now. Restart the body fade
    // before drawing it so the new section never renders once at full opacity
    // and then jumps to alpha 0 (which flashes on every switch but the first).
    if (g_state.section != g_state.last_section) {
        g_state.last_section = g_state.section;
        g_state.content_fade = 0.0f;
    }

    // The section body fades in when the sidebar selection changes.
    ImGui::BeginChild("##content", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const float footer = 40.0f * gui::ui_scale();
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, g_state.content_fade);
    ImGui::BeginChild("##body", ImVec2(0, -footer), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    switch (g_state.section) {
        case 1: draw_dataset_tab(); break;
        case 2: draw_config_tab(); break;
        case 3: draw_about_tab(); break;
        default: draw_train_tab(); break;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    draw_status_bar();
    ImGui::EndChild();

    ImGui::End();
}

void process_drop() {
    std::string path;
    {
        std::lock_guard<std::mutex> lock(g_state.drop_mtx);
        path.swap(g_state.pending_drop);
    }
    if (path.empty()) return;

    std::error_code ec;
    if (fs::is_directory(fs::u8path(path), ec)) {
        copy_to_buffer(g_state.dataset_path, sizeof(g_state.dataset_path), path);
        g_state.set_status(path, StatusKind::Info);
        return;
    }
    if (is_training_config_path(path)) {
        TrainingConfig config;
        std::string error;
        if (load_training_config(path, config, &error)) {
            g_state.apply_config(config);
            g_state.set_status(std::string(tr().config_loaded) + path, StatusKind::Success);
        } else {
            g_state.set_status(std::string(tr().config_load_failed) + error, StatusKind::Error);
        }
        return;
    }
    if (has_model_extension(path)) {
        copy_to_buffer(g_state.model_path, sizeof(g_state.model_path), path);
        g_state.update_family();
        if (g_state.preset == 0) g_state.apply_preset();
        g_state.set_status(path, StatusKind::Info);
    }
}

}  // namespace

int run_training_gui() {
    use_executable_directory();
    copy_to_buffer(g_state.models_dir, sizeof(g_state.models_dir), default_models_dir());
    g_state.refresh_models();
    if (g_state.model_path[0] == '\0' && !g_state.models.empty()) {
        copy_to_buffer(g_state.model_path, sizeof(g_state.model_path), g_state.models.front());
        g_state.model_index = 0;
        g_state.update_family();
    }
    g_state.apply_preset();
    g_state.set_status(tr().ready);

    gui::App app;
    app.class_name = "LuminaTrainDesktop";
    app.title      = "Lumina Artist Train";
    app.width      = 1360;
    app.height     = 880;
    app.draw       = []() { draw_root(); };
    app.on_drop    = [](const std::string& path) {
        std::lock_guard<std::mutex> lock(g_state.drop_mtx);
        g_state.pending_drop = path;
    };
    return gui::run(app);
}

int run_training_self_test(bool verbose) {
    use_executable_directory();
    copy_to_buffer(g_state.models_dir, sizeof(g_state.models_dir), default_models_dir());
    g_state.refresh_models();
    if (g_state.model_path[0] == '\0' && !g_state.models.empty()) {
        copy_to_buffer(g_state.model_path, sizeof(g_state.model_path), g_state.models.front());
        g_state.model_index = 0;
        g_state.update_family();
    }
    g_state.apply_preset();

    gui::App app;
    app.class_name = "LuminaTrainSelfTest";
    app.title      = "Lumina Artist Train";
    app.width      = 1280;
    app.height     = 860;
    app.draw       = []() { draw_root(); };
    return gui::run_self_test(app, 3, verbose);
}

}  // namespace lumina
