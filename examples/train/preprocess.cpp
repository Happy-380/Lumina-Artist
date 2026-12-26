#include "preprocess.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

#include "common/media_io.h"
#include "stable-diffusion.h"

namespace fs = std::filesystem;

namespace lumina {
namespace {

// Aspect-ratio bucketing: snap each sample to the nearest supported ratio at
// the requested resolution. Mirrors the original console preprocessor.
void choose_bucket(int width, int height, int resolution, int step, int& bucket_w, int& bucket_h) {
    if (step <= 0) step = 64;
    if (width <= 0 || height <= 0 || resolution <= 0) {
        bucket_w = bucket_h = resolution > 0 ? resolution : 512;
        return;
    }
    struct Ratio { double rw, rh; };
    static const Ratio ratios[] = {
        { 1, 1 }, { 4, 3 }, { 3, 4 }, { 3, 2 }, { 2, 3 }, { 16, 9 }, { 9, 16 }, { 2, 1 }, { 1, 2 }, { 5, 4 }, { 4, 5 }
    };
    const double aspect = (double) width / (double) height;
    const Ratio* best   = &ratios[0];
    double best_err     = 1e9;
    for (const Ratio& r : ratios) {
        const double err = std::fabs(std::log((r.rw / r.rh) / aspect));
        if (err < best_err) {
            best_err = err;
            best      = &r;
        }
    }
    const double area = (double) resolution * (double) resolution;
    int w = (int) std::lround(std::sqrt(area * best->rw / best->rh));
    int h = (int) std::lround(std::sqrt(area * best->rh / best->rw));
    w = std::max(step, (w / step) * step);
    h = std::max(step, (h / step) * step);
    bucket_w = w;
    bucket_h = h;
}

bool write_latent_cache(const std::string& path, const sd_tensor_f32_t& tensor) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return false;
    f.write("LAT1", 4);
    int32_t shape[3] = {
        (int32_t) tensor.shape[0],
        (int32_t) tensor.shape[1],
        (int32_t) tensor.shape[2],
    };
    f.write(reinterpret_cast<const char*>(shape), sizeof(shape));
    const size_t n = (size_t) shape[0] * shape[1] * shape[2];
    f.write(reinterpret_cast<const char*>(tensor.data), (std::streamsize) (n * sizeof(float)));
    return f.good();
}

bool write_cond_cache(const std::string& path, const sd_tensor_f32_t& tensor) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return false;
    f.write("CON1", 4);
    int32_t shape[2] = {
        (int32_t) tensor.shape[0],
        (int32_t) tensor.shape[1],
    };
    f.write(reinterpret_cast<const char*>(shape), sizeof(shape));
    const size_t n = (size_t) shape[0] * shape[1];
    f.write(reinterpret_cast<const char*>(tensor.data), (std::streamsize) (n * sizeof(float)));
    return f.good();
}

}  // namespace

PreprocessResult preprocess_dataset(const TrainingConfig& config, const PreprocessCallback& callback) {
    PreprocessResult result;

    std::string scan_error;
    std::vector<DatasetSampleInfo> samples =
        scan_dataset(config.dataset_dir, config.caption_extension, &scan_error);
    if (samples.empty()) {
        result.error = scan_error.empty() ? "empty dataset" : scan_error;
        return result;
    }
    result.total = (int) samples.size();

    sd_ctx_params_t params;
    sd_ctx_params_init(&params);
    params.model_path  = config.model_path.c_str();
    if (!config.vae_path.empty()) params.vae_path = config.vae_path.c_str();
    params.n_threads   = config.num_threads;
    params.enable_mmap = true;

    sd_ctx_t* ctx = new_sd_ctx(&params);
    if (ctx == nullptr) {
        result.error = "failed to load model '" + config.model_path + "'";
        return result;
    }

    for (const DatasetSampleInfo& sample : samples) {
        int w = 0;
        int h = 0;
        if (config.enable_bucketing) {
            choose_bucket(sample.width, sample.height, config.resolution, config.bucket_step, w, h);
        } else {
            // Bucketing disabled: force every sample onto a single square
            // `resolution x resolution` canvas. The loader centre-crops to the
            // target aspect ratio before resizing, so this is a clean square
            // crop rather than a stretch.
            const int step = config.bucket_step > 0 ? config.bucket_step : 64;
            const int base = std::max(config.resolution, step);
            const int side = std::max(step, (base / step) * step);
            w = h = side;
        }

        sd_image_t image = {};
        if (!load_sd_image_from_file(&image, sample.image_path.c_str(), w, h, 3)) {
            fprintf(stderr, "preprocess: cannot load %s\n", sample.image_path.c_str());
            continue;
        }
        sd_tensor_f32_t latent = {};
        if (!sd_encode_image_latents(ctx, image, &latent)) {
            fprintf(stderr, "preprocess: latent encoding failed for %s\n", sample.image_path.c_str());
            free(image.data);
            continue;
        }
        free(image.data);

        sd_tensor_f32_t cond = {};
        if (!sd_encode_text(ctx, sample.caption.c_str(), &cond)) {
            fprintf(stderr, "preprocess: text encoding failed for %s\n", sample.image_path.c_str());
            free_sd_tensor_f32(&latent);
            continue;
        }

        fs::path base = fs::u8path(sample.image_path);
        fs::path latent_path = base;
        latent_path.replace_extension(".latent");
        fs::path cond_path = base;
        cond_path.replace_extension(".cond");
        const bool wrote = write_latent_cache(latent_path.string(), latent) &&
                           write_cond_cache(cond_path.string(), cond);

        free_sd_tensor_f32(&latent);
        free_sd_tensor_f32(&cond);
        if (!wrote) {
            fprintf(stderr, "preprocess: cannot write cache for %s\n", sample.image_path.c_str());
            continue;
        }

        ++result.processed;
        if (callback) {
            PreprocessProgress progress;
            progress.done       = result.processed;
            progress.total      = result.total;
            progress.image_path = sample.image_path;
            if (!callback(progress)) {
                result.error = "cancelled";
                break;
            }
        }
    }

    free_sd_ctx(ctx);
    result.ok = result.processed > 0;
    if (!result.ok && result.error.empty()) result.error = "no sample could be preprocessed";
    return result;
}

}  // namespace lumina
