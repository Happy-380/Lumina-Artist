#ifndef __SD_MODEL_IO_LUMINA_IO_H__
#define __SD_MODEL_IO_LUMINA_IO_H__

#include <cstdint>
#include <string>
#include <vector>

// Lossless ".lumina" model container support.
//
// A `.lumina` file is a byte-exact, losslessly compressed copy of an original
// model file.  Weights are never quantized or pruned: the packer only applies a
// reversible reordering to tensor bytes (see scripts/lumina_pack.py), which is
// then DEFLATE-compressed as a single stream.  Detection is by the "LGGC" magic,
// so the extension is only a convention (`model.gguf` -> `model.gguf.lumina`).
//
// `lumina_resolve_path()` returns a path the regular model loaders can open:
// either the input unchanged, or a temporary file holding the restored original.
// The temporary file is reused across calls and cleaned up by the OS.  It is
// only used for formats that cannot be served from memory (e.g. torch `.pth`).

// true if the file starts with the Lumina container magic.
bool lumina_is_compressed_file(const std::string& path);

// Decode a Lumina container entirely into memory.  `out` receives the restored
// original bytes.  Returns false and sets `error` when provided on failure.
bool lumina_load_to_memory(const std::string& path, std::vector<uint8_t>& out, std::string* error = nullptr);

// If `path` points at a Lumina container, decompress it to a temporary file and
// return that path; otherwise return `path` unchanged.  On failure, returns an
// empty string and sets `error` when provided.
std::string lumina_resolve_path(const std::string& path, std::string* error = nullptr);

// Compress `src` into the lossless `.lumina` container at `dst`.  The original
// file is left untouched.  `level` is the DEFLATE level (0-9).  Returns false
// and sets `error` when provided on failure.  Detection of the inner model
// format is by content (GGUF, safetensors, otherwise a single opaque segment),
// so the result is byte-exact on decompression regardless of input format.
bool lumina_compress_file(const std::string& src,
                          const std::string& dst,
                          int level = 6,
                          std::string* error = nullptr);

// Convenience wrapper: compress `src` to `src + ".lumina"`.
bool lumina_compress_file_default(const std::string& src,
                                  int level = 6,
                                  std::string* error = nullptr);

#endif  // __SD_MODEL_IO_LUMINA_IO_H__
