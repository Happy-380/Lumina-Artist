#ifndef __LUMINA_GUI_I18N_H__
#define __LUMINA_GUI_I18N_H__

// Minimal UI translation layer shared by the Lumina-Artist desktop apps.
//
// The active language follows the Windows UI language at startup (Chinese for
// zh-* locales, English otherwise) and can be changed at runtime from the UI.
// Labels live in a single typed table so a missing field is a compile error.

#include <string>

namespace lumina::gui {

enum class Lang {
    English,
    Chinese,
};

// All user-facing labels. Grouped by area; a NULL entry falls back to English.
struct Strings {
    // generic
    const char* language;
    const char* theme;
    const char* theme_system;
    const char* theme_light;
    const char* theme_dark;
    const char* browse;
    const char* browse_model;
    const char* browse_folder;
    const char* refresh;
    const char* reset;
    const char* exit;
    const char* cancel;
    const char* close;
    const char* about;
    const char* status;
    const char* ready;
    const char* busy;
    const char* failed;
    const char* select_model_first;
    const char* select_dataset_first;
    const char* open_output_folder;
    const char* tagline;

    // tabs
    const char* tab_generate;
    const char* tab_compress;
    const char* tab_train;
    const char* tab_dataset;
    const char* tab_config;
    const char* tab_about;

    // route / strategy
    const char* route;
    const char* route_auto;
    const char* route_sd15;
    const char* route_sdxl;
    const char* route_lightning;
    const char* route_custom;
    const char* strategy;
    const char* strategy_direct;    // "Direct: generate %d x %d"
    const char* strategy_upscale;   // "Generate %d x %d -> ESRGAN x%d -> resize to %d x %d"
    const char* strategy_warn;
    const char* large_canvas;
    const char* lora;
    const char* lora_lightning;
    const char* adapters;
    const char* adapter;
    const char* add_adapter;
    const char* remove;
    const char* adapter_weight;
    const char* adapter_enabled;
    const char* apply_template;
    const char* adapter_hint;
    const char* no_adapters;
    const char* auto_refresh_hint;
    const char* upscaler;
    const char* preset;
    const char* model_family;
    const char* native_resolution;
    const char* upscaling;
    const char* resizing;
    const char* auto_detected;

    // model / paths
    const char* model;
    const char* model_hint;
    const char* models_folder;
    const char* vae_optional;
    const char* dataset_folder;
    const char* output_folder;
    const char* output_name;

    // generation
    const char* prompt;
    const char* negative_prompt;
    const char* generation;
    const char* width;
    const char* height;
    const char* steps;
    const char* seed;
    const char* randomize;
    const char* cfg_scale;
    const char* sampler;
    const char* batch;
    const char* generate_image;
    const char* generating;
    const char* image_generated;
    const char* image_failed;
    const char* model_load_failed;
    const char* no_model_selected;
    const char* preview;
    const char* preview_hint;

    // img2img
    const char* img2img;
    const char* init_image;
    const char* init_image_hint;
    const char* mask_image;
    const char* strength;
    const char* clear;
    const char* browse_image;
    const char* img2img_hint;

    // training
    const char* training;
    const char* training_params;
    const char* precision;
    const char* cpu_threads;
    const char* lora_rank;
    const char* lora_alpha;
    const char* learning_rate;
    const char* max_steps;
    const char* batch_size;
    const char* gradient_accumulation;
    const char* resolution;
    const char* save_every;
    const char* log_every;
    const char* target_modules;
    const char* weight_decay;
    const char* compress_checkpoints;
    const char* enable_bucketing;
    const char* caption_extension;
    const char* start_training;
    const char* stop_training;
    const char* training_finished;
    const char* training_failed;
    const char* training_cancelled;
    const char* training_running;
    const char* export_options;
    const char* export_adapter;
    const char* merge_with_base;
    const char* merged_name;
    const char* adapter_ready;
    const char* merged_ready;
    const char* merging;
    const char* loss;
    const char* speed;
    const char* step_of;
    const char* elapsed;

    // dataset
    const char* dataset_tools;
    const char* scan_dataset;
    const char* scanning;
    const char* dataset_empty;
    const char* samples_found;
    const char* column_image;
    const char* column_caption;
    const char* column_size;
    const char* open_dataset_folder;
    const char* preprocess_cache;
    const char* preprocess_hint;
    const char* preprocessing;
    const char* preprocess_done;
    const char* preprocess_failed;

    // config
    const char* config;
    const char* import_config;
    const char* export_config;
    const char* config_loaded;
    const char* config_load_failed;
    const char* config_saved;
    const char* config_save_failed;

    // compression
    const char* compression;
    const char* input_model;
    const char* level;
    const char* compress_lumina;
    const char* compressing;
    const char* compressed_to;
    const char* compression_failed;

    // low-memory decoding
    const char* low_memory;
    const char* taesd;
    const char* taesd_hint;
    const char* taesd_missing;
    const char* vae_tiling;
    const char* vae_tiling_hint;

    // about
    const char* about_body;
    const char* maintainer;
    const char* support;
    const char* license;
    const char* third_party;
    const char* third_party_note;
};

// Active language (never NULL).
Lang current_lang();

// Language implied by the operating system UI language.
Lang system_lang();

// Language to start with: honors the LUMINA_LANG environment override
// ("en"/"zh") and otherwise follows the system UI language.
Lang detect_lang();

void set_lang(Lang lang);
const char* lang_code(Lang lang);              // "en" / "zh"
const char* lang_display_name(Lang lang);      // "English" / "中文"

// Currently selected string table.
const Strings& tr();

}  // namespace lumina::gui

#endif  // __LUMINA_GUI_I18N_H__
