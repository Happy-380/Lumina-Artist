#include "runtime.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <regex>
#include <set>
#include <sstream>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <sys/sysinfo.h>
#endif

#include "common/common.h"
#include "common/log.h"

namespace fs = std::filesystem;

static std::string lower_ascii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

static bool is_supported_model_ext(const fs::path& p) {
    auto ext = lower_ascii(p.extension().string());
    return ext == ".gguf" || ext == ".pt" || ext == ".pth" || ext == ".safetensors" || ext == ".lumina";
}

// Heuristic used to keep auxiliary weights (LoRA, VAE, TAESD, upscalers) out of
// the selectable checkpoint list when scanners share a directory.
static bool looks_like_checkpoint(const std::string& stem) {
    const std::string s = lower_ascii(stem);
    static const char* kAuxiliary[] = {
        "lora", "lycoris", "taesd", "esrgan", "upscal", "vae",
        "control", "embedding", "textual", "ip-adapter", "ipadapter",
    };
    for (const char* keyword : kAuxiliary) {
        if (s.find(keyword) != std::string::npos) {
            return false;
        }
    }
    return true;
}

// Best-effort upscaler scale from the file name (e.g. "...x4plus...").  Used to
// avoid loading every file in a mixed upscaler directory just to read it.
static int upscaler_scale_from_name(const std::string& name) {
    static const std::regex scale_re("([0-9]+)x|x([0-9]+)", std::regex::icase);
    std::smatch match;
    if (!std::regex_search(name, match, scale_re)) {
        return 0;
    }
    const std::string digits = match[1].matched ? match[1].str() : match[2].str();
    try {
        const int scale = std::stoi(digits);
        if (scale >= 2 && scale <= 8) {
            return scale;
        }
    } catch (const std::exception&) {
    }
    return 0;
}

static const std::string k_base64_chars =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz"
    "0123456789+/";

std::string base64_encode(const std::vector<uint8_t>& bytes) {
    std::string ret;
    int val  = 0;
    int valb = -6;
    for (uint8_t c : bytes) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            ret.push_back(k_base64_chars[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) {
        ret.push_back(k_base64_chars[((val << 8) >> (valb + 8)) & 0x3F]);
    }
    while (ret.size() % 4) {
        ret.push_back('=');
    }
    return ret;
}

std::string normalize_output_format(std::string output_format) {
    std::transform(output_format.begin(), output_format.end(), output_format.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return output_format;
}

std::vector<std::string> supported_img_output_formats(bool allow_webp) {
    std::vector<std::string> formats = {"png", "jpeg"};
#ifdef SD_USE_WEBP
    if (allow_webp) {
        formats.push_back("webp");
    }
#else
    (void)allow_webp;
#endif
    return formats;
}

std::vector<std::string> supported_vid_output_formats() {
    std::vector<std::string> formats;
#ifdef SD_USE_WEBM
    formats.push_back("webm");
#endif
#ifdef SD_USE_WEBP
    formats.push_back("webp");
#endif
    formats.push_back("avi");
    return formats;
}

static std::string valid_vid_output_formats_message() {
    const std::vector<std::string> formats = supported_vid_output_formats();

    std::string message = "invalid output_format, must be one of [";
    for (size_t i = 0; i < formats.size(); ++i) {
        if (i > 0) {
            message += ", ";
        }
        message += formats[i];
    }
    message += "]";
    return message;
}

bool assign_output_options(ImgGenJobRequest& request,
                           std::string output_format,
                           int output_compression,
                           bool allow_webp,
                           std::string& error_message) {
    request.output_format      = normalize_output_format(std::move(output_format));
    request.output_compression = std::clamp(output_compression, 0, 100);

    const std::vector<std::string> valid_formats = supported_img_output_formats(allow_webp);
    const bool valid_format                      = std::find(valid_formats.begin(),
                                                             valid_formats.end(),
                                                             request.output_format) != valid_formats.end();
    if (!valid_format) {
        error_message = "invalid output_format, must be one of [";
        for (size_t i = 0; i < valid_formats.size(); ++i) {
            if (i > 0) {
                error_message += ", ";
            }
            error_message += valid_formats[i];
        }
        error_message += "]";
        return false;
    }

    return true;
}

bool assign_output_options(VidGenJobRequest& request,
                           std::string output_format,
                           int output_compression,
                           std::string& error_message) {
    request.output_format      = normalize_output_format(std::move(output_format));
    request.output_compression = std::clamp(output_compression, 0, 100);

    if (request.output_format == "avi") {
        return true;
    }

    if (request.output_format == "webm") {
#ifdef SD_USE_WEBM
        return true;
#else
        error_message = valid_vid_output_formats_message();
        return false;
#endif
    }

    if (request.output_format == "webp") {
#ifdef SD_USE_WEBP
        return true;
#else
        error_message = valid_vid_output_formats_message();
        return false;
#endif
    }

    error_message = valid_vid_output_formats_message();
    return false;
}

std::string video_mime_type(const std::string& output_format) {
    if (output_format == "webm") {
        return "video/webm";
    }
    if (output_format == "webp") {
        return "image/webp";
    }
    return "video/x-msvideo";
}

bool runtime_supports_generation_mode(const ServerRuntime& runtime, SDMode mode) {
    if (runtime.model_cache == nullptr) {
        return true;
    }
    std::lock_guard<std::mutex> lock(runtime.model_cache->active_mutex);
    if (runtime.model_cache->active_key.empty()) {
        // No model is resident yet; report optimistic capability and let the
        // on-demand load validate the actual model.
        return true;
    }
    if (mode == VID_GEN) {
        return runtime.model_cache->active_supports_vid;
    }
    if (mode == IMG_GEN) {
        return runtime.model_cache->active_supports_img;
    }
    return true;
}

std::string unsupported_generation_mode_error(SDMode mode) {
    if (mode == VID_GEN) {
        return "loaded model does not support vid_gen";
    }
    if (mode == IMG_GEN) {
        return "loaded model does not support img_gen";
    }
    return "loaded model does not support requested mode";
}

ArgOptions SDSvrParams::get_options() {
    ArgOptions options;

    options.string_options = {
        {"-l", "--listen-ip", "server listen ip (default: 127.0.0.1)", 0, &listen_ip},
        {"", "--serve-html-path", "path to HTML file to serve at root (optional)", 0, &serve_html_path},
        {"", "--models-dir", "directory scanned for models that can be loaded on demand (default: ./models)", 0, &models_dir},
    };

    options.int_options = {
        {"", "--listen-port", "server listen port (default: 35020)", &listen_port},
    };

    options.bool_options = {
        {"", "--color", "colors the logging tags according to level", true, &color},
    };

    auto on_help_arg = [&](int, const char**, int, bool& valid) {
        normal_exit = true;
        valid       = true;
        return -1;
    };

    options.manual_options = {
        {"-h", "--help", "show this help message and exit", on_help_arg},
    };
    add_log_options(options, log_level);
    return options;
}

bool SDSvrParams::validate() {
    if (listen_ip.empty()) {
        LOG_ERROR("error: the following arguments are required: listen_ip");
        return false;
    }

    if (listen_port < 0 || listen_port > 65535) {
        LOG_ERROR("error: listen_port should be in the range [0, 65535]");
        return false;
    }

    if (!serve_html_path.empty() && !fs::exists(serve_html_path)) {
        LOG_ERROR("error: serve_html_path file does not exist: %s", serve_html_path.c_str());
        return false;
    }

    if (!models_dir.empty()) {
        std::error_code ec;
        if (!fs::exists(models_dir, ec) || ec || !fs::is_directory(models_dir, ec) || ec) {
            // The implicit ./models folder may not exist (e.g. Docker mounts
            // models elsewhere and passes -m). Explicit directories are errors.
            if (models_dir == "models") {
                LOG_WARN("default models directory './models' not found; model discovery disabled");
                models_dir.clear();
            } else {
                LOG_ERROR("error: models_dir is not a directory: %s", models_dir.c_str());
                return false;
            }
        }
    }
    return true;
}

bool SDSvrParams::resolve_and_validate() {
    if (!validate()) {
        return false;
    }
    return true;
}

std::string SDSvrParams::to_string() const {
    std::ostringstream oss;
    oss << "SDSvrParams {\n"
        << "  log_level: " << log_level_name(log_level) << ",\n"
        << "  listen_ip: " << listen_ip << ",\n"
        << "  listen_port: \"" << listen_port << "\",\n"
        << "  serve_html_path: \"" << serve_html_path << "\",\n"
        << "  models_dir: \"" << models_dir << "\",\n"
        << "}";
    return oss.str();
}

namespace {

// Optional `models/adapters.txt` metadata: trigger words + recommended settings.
struct AdapterMetaFile {
    std::string trigger;
    std::string note;
    int steps = 0;
    float cfg = 0.0f;
    std::string sampler;
};

std::map<std::string, AdapterMetaFile> load_adapter_meta_file(const std::string& dir) {
    std::map<std::string, AdapterMetaFile> meta;
    if (dir.empty()) return meta;
    std::error_code ec;
    const fs::path path = fs::u8path(dir) / u8"adapters.txt";
    if (!fs::exists(path, ec) || !fs::is_regular_file(path, ec)) return meta;
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return meta;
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
        AdapterMetaFile m;
        if (fields.size() > 1) m.trigger = fields[1];
        if (fields.size() > 2 && !fields[2].empty()) m.steps = std::atoi(fields[2].c_str());
        if (fields.size() > 3 && !fields[3].empty()) m.cfg = std::strtof(fields[3].c_str(), nullptr);
        if (fields.size() > 4) m.sampler = fields[4];
        if (fields.size() > 5) m.note = fields[5];
        meta[fields[0]] = std::move(m);
    }
    return meta;
}

}  // namespace

void refresh_lora_cache(ServerRuntime& rt) {
    std::vector<LoraEntry> new_cache;

    fs::path lora_dir = rt.ctx_params->lora_model_dir;
    std::error_code ec;
    if (fs::exists(lora_dir, ec) && !ec && fs::is_directory(lora_dir, ec) && !ec) {
        try {
            auto it = fs::recursive_directory_iterator(
                lora_dir,
                fs::directory_options::skip_permission_denied,
                ec);
            auto end = fs::recursive_directory_iterator();
            while (!ec && it != end) {
                std::error_code entry_ec;
                bool is_reg = it->is_regular_file(entry_ec);
                if (entry_ec || !is_reg) {
                    it.increment(ec);
                    continue;
                }
                const fs::path& p = it->path();
                if (!is_supported_model_ext(p)) {
                    it.increment(ec);
                    continue;
                }
                const std::string lora_scan_name = lower_ascii(p.filename().u8string());
                if (lora_scan_name.find("lora") == std::string::npos &&
                    lora_scan_name.find("lycoris") == std::string::npos &&
                    lora_scan_name.find("adapter") == std::string::npos) {
                    it.increment(ec);
                    continue;
                }

                LoraEntry lora_entry;
                // `p.stem()` drops `.lumina`; also drop the inner model extension
                // so `anime-ghibli-lora.safetensors.lumina` reads as `anime-ghibli-lora`.
                std::string lora_name = p.stem().u8string();
                for (const char* ext : { ".safetensors", ".gguf", ".ckpt", ".pt", ".pth" }) {
                    const size_t len = std::strlen(ext);
                    if (lora_name.size() > len && lora_name.compare(lora_name.size() - len, len, ext) == 0) {
                        lora_name.erase(lora_name.size() - len);
                        break;
                    }
                }
                lora_entry.name     = std::move(lora_name);
                lora_entry.fullpath = p.u8string();
                std::string rel     = p.lexically_relative(lora_dir).u8string();
                std::replace(rel.begin(), rel.end(), '\\', '/');
                lora_entry.path = rel;

                new_cache.push_back(std::move(lora_entry));
                it.increment(ec);
            }
        } catch (const std::exception& e) {
            LOG_WARN("error while scanning lora directory '%s': %s", lora_dir.string().c_str(), e.what());
            return;
        }
    }

    if (ec) {
        LOG_WARN("error while scanning lora directory '%s': %s", lora_dir.string().c_str(), ec.message().c_str());
        return;
    }

    std::sort(new_cache.begin(), new_cache.end(), [](const LoraEntry& a, const LoraEntry& b) {
        return a.path < b.path;
    });

    // Attach optional prompt-template metadata for the GUI/WebUI auto-fill.
    const std::string meta_dir = !lora_dir.empty()
                                     ? lora_dir.string()
                                     : (rt.svr_params != nullptr ? rt.svr_params->models_dir : std::string());
    if (!meta_dir.empty()) {
        const auto meta = load_adapter_meta_file(meta_dir);
        for (auto& entry : new_cache) {
            auto it = meta.find(entry.name);
            if (it == meta.end()) continue;
            entry.trigger = it->second.trigger;
            entry.note    = it->second.note;
            entry.steps   = it->second.steps;
            entry.cfg     = it->second.cfg;
            entry.sampler = it->second.sampler;
        }
    }

    {
        std::lock_guard<std::mutex> lock(*rt.lora_mutex);
        *rt.lora_cache = std::move(new_cache);
    }
}

std::string get_lora_full_path(ServerRuntime& rt, const std::string& path) {
    std::lock_guard<std::mutex> lock(*rt.lora_mutex);
    auto it = std::find_if(rt.lora_cache->begin(), rt.lora_cache->end(),
                           [&](const LoraEntry& entry) { return entry.path == path; });
    return it != rt.lora_cache->end() ? it->fullpath : "";
}

void refresh_upscaler_cache(ServerRuntime& rt) {
    std::vector<UpscalerEntry> new_cache;
    std::vector<UpscalerEntry> previous_cache;
    {
        std::lock_guard<std::mutex> lock(*rt.upscaler_mutex);
        previous_cache = *rt.upscaler_cache;
    }

    fs::path upscaler_dir = rt.ctx_params->hires_upscalers_dir;
    std::error_code ec;
    if (fs::exists(upscaler_dir, ec) && !ec && fs::is_directory(upscaler_dir, ec) && !ec) {
        try {
            auto it = fs::directory_iterator(
                upscaler_dir,
                fs::directory_options::skip_permission_denied,
                ec);
            auto end = fs::directory_iterator();
            while (!ec && it != end) {
                std::error_code entry_ec;
                bool is_reg = it->is_regular_file(entry_ec);
                if (entry_ec || !is_reg) {
                    it.increment(ec);
                    continue;
                }
                const fs::path& p = it->path();
                if (!is_supported_model_ext(p)) {
                    it.increment(ec);
                    continue;
                }

                UpscalerEntry upscaler_entry;
                upscaler_entry.name = p.stem().u8string();
                std::error_code abs_ec;
                fs::path abs_path         = fs::absolute(p, abs_ec);
                upscaler_entry.fullpath   = (abs_ec ? p : abs_path.lexically_normal()).u8string();
                upscaler_entry.model_name = "ESRGAN_4x";
                upscaler_entry.path       = p.filename().u8string();

                std::error_code size_ec;
                upscaler_entry.file_size = it->file_size(size_ec);
                if (size_ec) {
                    it.increment(ec);
                    continue;
                }

                std::error_code time_ec;
                upscaler_entry.last_modified        = it->last_write_time(time_ec);
                auto previous                       = std::find_if(previous_cache.begin(), previous_cache.end(), [&](const UpscalerEntry& cached) {
                    return cached.fullpath == upscaler_entry.fullpath &&
                           cached.file_size == upscaler_entry.file_size &&
                           (!time_ec && cached.last_modified == upscaler_entry.last_modified);
                });
                // Never load models while scanning: a mixed --hires-upscalers-dir
                // would otherwise pull every checkpoint into RAM.  Derive the
                // scale from the name and let the upscale endpoint verify it.
                upscaler_entry.image_upscale_factor = previous != previous_cache.end()
                                                          ? previous->image_upscale_factor
                                                          : upscaler_scale_from_name(upscaler_entry.name);
                if (upscaler_entry.image_upscale_factor <= 0) {
                    it.increment(ec);
                    continue;
                }
                upscaler_entry.scale      = upscaler_entry.image_upscale_factor;
                upscaler_entry.model_name = "ESRGAN_" + std::to_string(upscaler_entry.scale) + "x";

                new_cache.push_back(std::move(upscaler_entry));
                it.increment(ec);
            }
        } catch (const std::exception& e) {
            LOG_WARN("error while scanning upscalers directory '%s': %s", upscaler_dir.string().c_str(), e.what());
            return;
        }
    }

    if (ec) {
        LOG_WARN("error while scanning upscalers directory '%s': %s", upscaler_dir.string().c_str(), ec.message().c_str());
        return;
    }

    std::sort(new_cache.begin(), new_cache.end(), [](const UpscalerEntry& a, const UpscalerEntry& b) {
        return a.name < b.name;
    });

    {
        std::lock_guard<std::mutex> lock(*rt.upscaler_mutex);
        *rt.upscaler_cache = std::move(new_cache);
    }
}

int64_t unix_timestamp_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

LoadedModel::~LoadedModel() {
    if (sd_ctx != nullptr) {
        free_sd_ctx(sd_ctx);
        sd_ctx = nullptr;
    }
}

namespace {

size_t total_physical_memory_bytes() {
#if defined(_WIN32)
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        return static_cast<size_t>(status.ullTotalPhys);
    }
    return SIZE_MAX;
#elif defined(__linux__)
    struct sysinfo info;
    if (sysinfo(&info) == 0) {
        return static_cast<size_t>(info.totalram) * static_cast<size_t>(info.mem_unit);
    }
    return SIZE_MAX;
#else
    return SIZE_MAX;
#endif
}

size_t model_residency_budget() {
    const size_t total = total_physical_memory_bytes();
    if (total == SIZE_MAX) {
        return SIZE_MAX;
    }
    // Reserve roughly half the machine for the OS, activations and the runtime
    // so a second model is only kept resident when RAM is comfortably sufficient.
    return total / 2;
}

size_t resident_weight_bytes(const ModelCache& cache, const std::string& exclude_key) {
    size_t total = 0;
    for (const auto& entry : cache.models) {
        if (entry.first == exclude_key) {
            continue;
        }
        total += static_cast<size_t>(entry.second->estimated_bytes);
    }
    return total;
}

void evict_for_new_model(ServerRuntime& rt, const std::string& new_key, size_t new_bytes) {
    ModelCache& cache   = *rt.model_cache;
    const size_t budget = model_residency_budget();
    if (budget == SIZE_MAX) {
        return;
    }

    while (resident_weight_bytes(cache, new_key) + new_bytes > budget) {
        auto lru        = cache.models.end();
        uint64_t oldest = UINT64_MAX;
        for (auto it = cache.models.begin(); it != cache.models.end(); ++it) {
            if (it->first == new_key) {
                continue;
            }
            if (it->second->last_used < oldest) {
                oldest = it->second->last_used;
                lru    = it;
            }
        }
        if (lru == cache.models.end()) {
            break;  // only the model being loaded remains
        }
        LOG_INFO("evicting model to satisfy memory budget: %s", lru->first.c_str());
        {
            std::lock_guard<std::mutex> lock(cache.active_mutex);
            if (cache.active_key == lru->first) {
                cache.active_key.clear();
                cache.active_supports_img = true;
                cache.active_supports_vid = true;
                rt.sd_ctx = nullptr;
            }
        }
        cache.models.erase(lru);
    }
}

std::string canonical_model_path(const std::string& path) {
    std::error_code ec;
    auto normalized = std::filesystem::u8path(path).lexically_normal();
    auto absolute   = std::filesystem::absolute(normalized, ec);
    return (ec ? normalized : absolute).u8string();
}

std::string resolve_model_spec(const ServerRuntime& rt, const std::string& spec, std::string& error) {
    std::string wanted = spec;
    if (wanted.empty()) {
        wanted = runtime_default_model(rt);
    }
    if (wanted.empty()) {
        error = "no model was selected and no default model is configured";
        return {};
    }

    std::error_code ec;
    if (std::filesystem::is_regular_file(std::filesystem::u8path(wanted), ec) && !ec) {
        return canonical_model_path(wanted);
    }

    std::lock_guard<std::mutex> lock(*rt.model_list_mutex);
    for (const auto& entry : *rt.model_list) {
        if (entry.name == wanted || entry.path == wanted || entry.fullpath == wanted) {
            return entry.fullpath;
        }
    }
    error = "model not found: " + wanted;
    return {};
}

}  // namespace

void refresh_model_list(ServerRuntime& rt) {
    std::vector<ModelEntry> new_list;
    std::set<std::string> seen;

    auto add_entry = [&](const std::string& fullpath) {
        std::error_code ec;
        const std::string normalized = canonical_model_path(fullpath);
        if (!seen.insert(normalized).second) {
            return;
        }
        ModelEntry entry;
        entry.fullpath  = normalized;
        entry.path      = normalized;
        entry.name      = std::filesystem::u8path(normalized).stem().u8string();
        entry.file_size = std::filesystem::file_size(std::filesystem::u8path(normalized), ec);
        if (ec) {
            entry.file_size = 0;
        }
        new_list.push_back(std::move(entry));
    };

    std::string dir = rt.svr_params->models_dir;
    if (dir.empty() && !rt.ctx_params->model_path.empty()) {
        dir = std::filesystem::u8path(rt.ctx_params->model_path).parent_path().u8string();
    }

    if (!dir.empty()) {
        fs::path root = fs::u8path(dir);
        std::error_code ec;
        if (fs::exists(root, ec) && !ec && fs::is_directory(root, ec) && !ec) {
            try {
                auto it  = fs::recursive_directory_iterator(root,
                                                           fs::directory_options::skip_permission_denied,
                                                           ec);
                auto end = fs::recursive_directory_iterator();
                while (!ec && it != end) {
                    std::error_code entry_ec;
                    if (it->is_regular_file(entry_ec) && !entry_ec && is_supported_model_ext(it->path()) &&
                        looks_like_checkpoint(it->path().stem().u8string())) {
                        add_entry(it->path().u8string());
                    }
                    it.increment(ec);
                }
            } catch (const std::exception& e) {
                LOG_WARN("error while scanning models directory '%s': %s", dir.c_str(), e.what());
            }
        }
    }

    if (!rt.ctx_params->model_path.empty()) {
        add_entry(rt.ctx_params->model_path);
    }

    std::sort(new_list.begin(), new_list.end(), [](const ModelEntry& a, const ModelEntry& b) {
        return a.name < b.name;
    });

    {
        std::lock_guard<std::mutex> lock(*rt.model_list_mutex);
        *rt.model_list = std::move(new_list);
    }
}

std::vector<ModelEntry> snapshot_model_list(ServerRuntime& rt) {
    std::lock_guard<std::mutex> lock(*rt.model_list_mutex);
    return *rt.model_list;
}

std::string runtime_default_model(const ServerRuntime& rt) {
    if (!rt.ctx_params->model_path.empty()) {
        return canonical_model_path(rt.ctx_params->model_path);
    }
    std::lock_guard<std::mutex> lock(*rt.model_list_mutex);
    if (!rt.model_list->empty()) {
        return rt.model_list->front().fullpath;
    }
    return {};
}

std::string runtime_active_model(const ServerRuntime& rt) {
    if (rt.model_cache == nullptr) {
        return {};
    }
    std::lock_guard<std::mutex> lock(rt.model_cache->active_mutex);
    return rt.model_cache->active_key;
}

sd_ctx_t* runtime_acquire_model_locked(ServerRuntime& rt, const std::string& model_spec, std::string& error) {
    if (rt.model_cache == nullptr) {
        error = "model cache is not initialized";
        return nullptr;
    }
    ModelCache& cache = *rt.model_cache;

    const std::string key = resolve_model_spec(rt, model_spec, error);
    if (key.empty()) {
        return nullptr;
    }

    auto it = cache.models.find(key);
    if (it != cache.models.end()) {
        it->second->last_used = ++cache.clock;
        {
            std::lock_guard<std::mutex> lock(cache.active_mutex);
            cache.active_key          = key;
            cache.active_supports_img = it->second->supports_img;
            cache.active_supports_vid = it->second->supports_vid;
        }
        rt.sd_ctx = it->second->sd_ctx;
        return rt.sd_ctx;
    }

    auto params        = std::make_unique<SDContextParams>(*rt.ctx_params);
    params->model_path = key;
    if (!rt.ctx_params->model_path.empty() && key != canonical_model_path(rt.ctx_params->model_path)) {
        // Selecting a checkpoint other than the configured default must not keep
        // the default's split component paths pointing at the wrong model.
        params->diffusion_model_path.clear();
        params->high_noise_diffusion_model_path.clear();
        params->uncond_diffusion_model_path.clear();
    }

    std::error_code ec;
    uintmax_t estimated = std::filesystem::file_size(std::filesystem::u8path(key), ec);
    if (ec) {
        estimated = 0;
    }

    evict_for_new_model(rt, key, static_cast<size_t>(estimated));

    LOG_INFO("loading model on demand: %s", key.c_str());
    sd_ctx_params_t sd_params = params->to_sd_ctx_params_t(false);
    SDCtxPtr new_ctx(new_sd_ctx(&sd_params));
    if (new_ctx == nullptr) {
        error = "failed to load model: " + key;
        return nullptr;
    }

    auto loaded             = std::make_unique<LoadedModel>();
    loaded->key             = key;
    loaded->display_path    = key;
    loaded->estimated_bytes = estimated;
    loaded->last_used       = ++cache.clock;
    loaded->supports_img    = sd_ctx_supports_image_generation(new_ctx.get());
    loaded->supports_vid    = sd_ctx_supports_video_generation(new_ctx.get());
    loaded->params          = std::move(params);
    loaded->sd_ctx          = new_ctx.release();

    {
        std::lock_guard<std::mutex> lock(cache.active_mutex);
        cache.active_key          = key;
        cache.active_supports_img = loaded->supports_img;
        cache.active_supports_vid = loaded->supports_vid;
    }
    rt.sd_ctx         = loaded->sd_ctx;
    cache.models[key] = std::move(loaded);
    return rt.sd_ctx;
}
