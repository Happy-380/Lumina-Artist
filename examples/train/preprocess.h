#ifndef __LUMINA_TRAIN_PREPROCESS_H__
#define __LUMINA_TRAIN_PREPROCESS_H__

// Dataset preprocessing shared by the Lumina-Train console and desktop GUI.
//
// Preprocessing runs the frozen VAE and text encoder once per sample and caches
// the latents / text conditioning next to the image, so `train_lora` only needs
// the UNet.

#include <functional>
#include <string>

#include "training/training.h"

namespace lumina {

struct PreprocessProgress {
    int done         = 0;
    int total        = 0;
    std::string image_path;
};

// Return false to cancel the run.
using PreprocessCallback = std::function<bool(const PreprocessProgress&)>;

struct PreprocessResult {
    bool ok    = false;
    int processed = 0;
    int total     = 0;
    std::string error;
};

// Encode every sample in `config.dataset_dir` using the VAE / text encoder from
// `config.model_path` and write `<image>.latent` / `<image>.cond` caches.
PreprocessResult preprocess_dataset(const TrainingConfig& config,
                                    const PreprocessCallback& callback = nullptr);

}  // namespace lumina

#endif  // __LUMINA_TRAIN_PREPROCESS_H__
