#include "lumina_io.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <new>
#include <string>
#include <vector>

#include "core/util.h"

// ---------------------------------------------------------------------------
// Minimal declarations for the miniz inflate API.
//
// The implementation lives in thirdparty/zip.c (compiled into the zip object
// library and linked into the library).  thirdparty/miniz.h embeds its own
// single-file implementation, so including it here would define the symbols a
// second time.  Declaring only what is needed keeps this translation unit
// independent; the struct layout is intentionally mirrored from miniz.h and
// must be kept in sync with it.
// ---------------------------------------------------------------------------
typedef unsigned long lumina_mz_ulong;
typedef void* (*lumina_mz_alloc_func)(void* opaque, size_t items, size_t size);
typedef void (*lumina_mz_free_func)(void* opaque, void* address);
struct lumina_mz_internal_state;
typedef struct lumina_mz_stream_s {
    const unsigned char* next_in;
    unsigned int avail_in;
    lumina_mz_ulong total_in;
    unsigned char* next_out;
    unsigned int avail_out;
    lumina_mz_ulong total_out;
    char* msg;
    struct lumina_mz_internal_state* state;
    lumina_mz_alloc_func zalloc;
    lumina_mz_free_func zfree;
    void* opaque;
    int data_type;
    lumina_mz_ulong adler;
    lumina_mz_ulong reserved;
} lumina_mz_stream;

extern "C" {
int mz_inflateInit(lumina_mz_stream* strm);
int mz_inflate(lumina_mz_stream* strm, int flush);
int mz_inflateEnd(lumina_mz_stream* strm);
int mz_deflateInit(lumina_mz_stream* strm, int level);
int mz_deflate(lumina_mz_stream* strm, int flush);
int mz_deflateEnd(lumina_mz_stream* strm);
}

namespace {

constexpr char LUMINA_MAGIC[4] = { 'L', 'G', 'G', 'C' };

constexpr uint32_t LUMINA_VERSION = 3;

constexpr int MZ_OK_          = 0;
constexpr int MZ_STREAM_END_  = 1;
constexpr int MZ_NO_FLUSH_    = 0;
constexpr int MZ_BUF_ERROR_   = -5;

// Segment transform ids, mirrored by scripts/lumina_pack.py.
enum LuminaTransform : uint32_t {
    LUMINA_IDENTITY = 0,
    LUMINA_PLANE2   = 1,
    LUMINA_PLANE4   = 2,
    LUMINA_PLANE8   = 3,
    LUMINA_Q4_0     = 4,
    LUMINA_Q4_1     = 5,
    LUMINA_Q5_0     = 6,
    LUMINA_Q5_1     = 7,
    LUMINA_Q8_0     = 8,
    LUMINA_Q8_1     = 9,
    LUMINA_Q4_K     = 10,
    LUMINA_Q6_K     = 11,
};

uint64_t fnv1a(const std::string& value) {
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : value) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

bool read_native(std::ifstream& file, void* dst, size_t bytes) {
    if (bytes == 0) {
        return true;
    }
    file.read(static_cast<char*>(dst), static_cast<std::streamsize>(bytes));
    return static_cast<size_t>(file.gcount()) == bytes;
}

class LuminaInflater {
public:
    explicit LuminaInflater(std::ifstream& input) : input_(input) {
        in_buf_.resize(4 * 1024 * 1024);
        std::memset(&stream_, 0, sizeof(stream_));
        if (mz_inflateInit(&stream_) == MZ_OK_) {
            ok_ = true;
        }
    }

    ~LuminaInflater() {
        if (ok_) {
            mz_inflateEnd(&stream_);
        }
    }

    bool ok() const { return ok_; }

    bool read(void* dst, size_t bytes) {
        if (!ok_) {
            return false;
        }
        unsigned char* out = static_cast<unsigned char*>(dst);
        size_t produced_total = 0;
        while (produced_total < bytes) {
            if (stream_.avail_in == 0 && !eof_) {
                input_.read(reinterpret_cast<char*>(in_buf_.data()),
                            static_cast<std::streamsize>(in_buf_.size()));
                std::streamsize got = input_.gcount();
                if (got <= 0) {
                    eof_ = true;
                    got  = 0;
                }
                stream_.next_in  = in_buf_.data();
                stream_.avail_in = static_cast<unsigned int>(got);
            }

            const size_t want = std::min<size_t>(bytes - produced_total, UINT32_MAX);
            stream_.next_out  = out + produced_total;
            stream_.avail_out = static_cast<unsigned int>(want);

            const int ret          = mz_inflate(&stream_, MZ_NO_FLUSH_);
            const size_t produced  = want - stream_.avail_out;
            produced_total        += produced;

            if (ret == MZ_STREAM_END_) {
                return produced_total == bytes;
            }
            if (ret != MZ_OK_) {
                if (ret == MZ_BUF_ERROR_ && produced == 0 && eof_) {
                    return false;
                }
                if (ret != MZ_BUF_ERROR_) {
                    return false;
                }
            }
            if (produced == 0 && eof_ && stream_.avail_in == 0) {
                return false;
            }
        }
        return true;
    }

private:
    std::ifstream& input_;
    lumina_mz_stream stream_{};
    std::vector<unsigned char> in_buf_;
    bool eof_ = false;
    bool ok_  = false;
};

// Destination for reconstructed bytes: either an output file or a memory blob.
class ChunkSink {
public:
    virtual ~ChunkSink() = default;
    virtual bool write(const unsigned char* data, size_t bytes) = 0;
};

class FileChunkSink : public ChunkSink {
public:
    explicit FileChunkSink(std::ofstream& output) : output_(output) {}

    bool write(const unsigned char* data, size_t bytes) override {
        output_.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(bytes));
        return output_.good();
    }

private:
    std::ofstream& output_;
};

class MemoryChunkSink : public ChunkSink {
public:
    MemoryChunkSink(std::vector<unsigned char>& output, uint64_t expected_size)
        : output_(output), offset_(0) {
        output_.resize(static_cast<size_t>(expected_size));
    }

    bool write(const unsigned char* data, size_t bytes) override {
        if (offset_ > output_.size() || bytes > output_.size() - offset_) {
            return false;
        }
        if (bytes > 0) {
            std::memcpy(output_.data() + offset_, data, bytes);
        }
        offset_ += bytes;
        return true;
    }

    bool complete() const { return offset_ == output_.size(); }

private:
    std::vector<unsigned char>& output_;
    size_t offset_;
};

// Buffers reconstructed bytes so transforms can write small blocks.
class ChunkWriter {
public:
    explicit ChunkWriter(ChunkSink& sink) : sink_(sink) {
        buf_.reserve(1 << 20);
    }

    void append(const unsigned char* data, size_t bytes) {
        buf_.insert(buf_.end(), data, data + bytes);
        if (buf_.size() >= (1u << 20)) {
            flush();
        }
    }

    bool flush() {
        if (!buf_.empty()) {
            if (!sink_.write(buf_.data(), buf_.size())) {
                return false;
            }
            buf_.clear();
        }
        return true;
    }

private:
    ChunkSink& sink_;
    std::vector<unsigned char> buf_;
};

bool inverse_plane(const std::vector<unsigned char>& in, size_t width, ChunkWriter& writer) {
    const size_t n = in.size();
    if (width == 0 || n % width != 0) {
        return false;
    }
    const size_t rows = n / width;
    std::vector<unsigned char> block(width);
    for (size_t i = 0; i < rows; ++i) {
        for (size_t j = 0; j < width; ++j) {
            block[j] = in[j * rows + i];
        }
        writer.append(block.data(), width);
    }
    return true;
}

// Inverts the two-byte 4-bit de-interleaving shared by every quantized type:
// the input holds the low nibbles of each byte pair followed by the high ones.
inline void rebuild_nibbles(const unsigned char* lo,
                            const unsigned char* hi,
                            size_t pairs,
                            unsigned char* out) {
    for (size_t k = 0; k < pairs; ++k) {
        const unsigned char a = lo[k];
        const unsigned char b = hi[k];
        out[2 * k]     = static_cast<unsigned char>((a & 0x0F) | ((b & 0x0F) << 4));
        out[2 * k + 1] = static_cast<unsigned char>((a >> 4) | ((b >> 4) << 4));
    }
}

bool inverse_q4_0(const std::vector<unsigned char>& in, ChunkWriter& writer) {
    const size_t nb = in.size() / 18;
    if (nb * 18 != in.size()) {
        return false;
    }
    const unsigned char* d_lo = in.data();
    const unsigned char* d_hi = d_lo + nb;
    const unsigned char* lo   = d_hi + nb;
    const unsigned char* hi   = lo + 8 * nb;
    unsigned char block[18];
    for (size_t i = 0; i < nb; ++i) {
        block[0] = d_lo[i];
        block[1] = d_hi[i];
        rebuild_nibbles(lo + 8 * i, hi + 8 * i, 8, block + 2);
        writer.append(block, sizeof(block));
    }
    return true;
}

bool inverse_q4_1(const std::vector<unsigned char>& in, ChunkWriter& writer) {
    const size_t nb = in.size() / 20;
    if (nb * 20 != in.size()) {
        return false;
    }
    const unsigned char* d_lo = in.data();
    const unsigned char* d_hi = d_lo + nb;
    const unsigned char* m_lo = d_hi + nb;
    const unsigned char* m_hi = m_lo + nb;
    const unsigned char* lo   = m_hi + nb;
    const unsigned char* hi   = lo + 8 * nb;
    unsigned char block[20];
    for (size_t i = 0; i < nb; ++i) {
        block[0] = d_lo[i];
        block[1] = d_hi[i];
        block[2] = m_lo[i];
        block[3] = m_hi[i];
        rebuild_nibbles(lo + 8 * i, hi + 8 * i, 8, block + 4);
        writer.append(block, sizeof(block));
    }
    return true;
}

bool inverse_q5_0(const std::vector<unsigned char>& in, ChunkWriter& writer) {
    const size_t nb = in.size() / 22;
    if (nb * 22 != in.size()) {
        return false;
    }
    const unsigned char* d_lo = in.data();
    const unsigned char* d_hi = d_lo + nb;
    const unsigned char* qh   = d_hi + nb;
    const unsigned char* lo   = qh + 4 * nb;
    const unsigned char* hi   = lo + 8 * nb;
    unsigned char block[22];
    for (size_t i = 0; i < nb; ++i) {
        block[0] = d_lo[i];
        block[1] = d_hi[i];
        std::memcpy(block + 2, qh + 4 * i, 4);
        rebuild_nibbles(lo + 8 * i, hi + 8 * i, 8, block + 6);
        writer.append(block, sizeof(block));
    }
    return true;
}

bool inverse_q5_1(const std::vector<unsigned char>& in, ChunkWriter& writer) {
    const size_t nb = in.size() / 24;
    if (nb * 24 != in.size()) {
        return false;
    }
    const unsigned char* d_lo = in.data();
    const unsigned char* d_hi = d_lo + nb;
    const unsigned char* m_lo = d_hi + nb;
    const unsigned char* m_hi = m_lo + nb;
    const unsigned char* qh   = m_hi + nb;
    const unsigned char* lo   = qh + 4 * nb;
    const unsigned char* hi   = lo + 8 * nb;
    unsigned char block[24];
    for (size_t i = 0; i < nb; ++i) {
        block[0] = d_lo[i];
        block[1] = d_hi[i];
        block[2] = m_lo[i];
        block[3] = m_hi[i];
        std::memcpy(block + 4, qh + 4 * i, 4);
        rebuild_nibbles(lo + 8 * i, hi + 8 * i, 8, block + 8);
        writer.append(block, sizeof(block));
    }
    return true;
}

bool inverse_q8_0(const std::vector<unsigned char>& in, ChunkWriter& writer) {
    const size_t nb = in.size() / 34;
    if (nb * 34 != in.size()) {
        return false;
    }
    const unsigned char* d_lo = in.data();
    const unsigned char* d_hi = d_lo + nb;
    const unsigned char* qs   = d_hi + nb;
    unsigned char block[34];
    for (size_t i = 0; i < nb; ++i) {
        block[0] = d_lo[i];
        block[1] = d_hi[i];
        std::memcpy(block + 2, qs + 32 * i, 32);
        writer.append(block, sizeof(block));
    }
    return true;
}

bool inverse_q8_1(const std::vector<unsigned char>& in, ChunkWriter& writer) {
    const size_t nb = in.size() / 36;
    if (nb * 36 != in.size()) {
        return false;
    }
    const unsigned char* d_lo = in.data();
    const unsigned char* d_hi = d_lo + nb;
    const unsigned char* s_lo = d_hi + nb;
    const unsigned char* s_hi = s_lo + nb;
    const unsigned char* qs   = s_hi + nb;
    unsigned char block[36];
    for (size_t i = 0; i < nb; ++i) {
        block[0] = d_lo[i];
        block[1] = d_hi[i];
        block[2] = s_lo[i];
        block[3] = s_hi[i];
        std::memcpy(block + 4, qs + 32 * i, 32);
        writer.append(block, sizeof(block));
    }
    return true;
}

bool inverse_q4_k(const std::vector<unsigned char>& in, ChunkWriter& writer) {
    const size_t nb = in.size() / 144;
    if (nb * 144 != in.size()) {
        return false;
    }
    const unsigned char* d_lo    = in.data();
    const unsigned char* d_hi    = d_lo + nb;
    const unsigned char* dmin_lo = d_hi + nb;
    const unsigned char* dmin_hi = dmin_lo + nb;
    const unsigned char* scales  = dmin_hi + nb;
    const unsigned char* lo      = scales + 12 * nb;
    const unsigned char* hi      = lo + 64 * nb;
    unsigned char block[144];
    for (size_t i = 0; i < nb; ++i) {
        block[0] = d_lo[i];
        block[1] = d_hi[i];
        block[2] = dmin_lo[i];
        block[3] = dmin_hi[i];
        std::memcpy(block + 4, scales + 12 * i, 12);
        rebuild_nibbles(lo + 64 * i, hi + 64 * i, 64, block + 16);
        writer.append(block, sizeof(block));
    }
    return true;
}

bool inverse_q6_k(const std::vector<unsigned char>& in, ChunkWriter& writer) {
    const size_t nb = in.size() / 210;
    if (nb * 210 != in.size()) {
        return false;
    }
    const unsigned char* lo     = in.data();
    const unsigned char* hi     = lo + 64 * nb;
    const unsigned char* qh     = hi + 64 * nb;
    const unsigned char* scales = qh + 64 * nb;
    const unsigned char* d_lo   = scales + 16 * nb;
    const unsigned char* d_hi   = d_lo + nb;
    unsigned char block[210];
    for (size_t i = 0; i < nb; ++i) {
        rebuild_nibbles(lo + 64 * i, hi + 64 * i, 64, block);
        std::memcpy(block + 128, qh + 64 * i, 64);
        std::memcpy(block + 192, scales + 16 * i, 16);
        block[208] = d_lo[i];
        block[209] = d_hi[i];
        writer.append(block, sizeof(block));
    }
    return true;
}

bool inverse_segment(uint32_t transform, const std::vector<unsigned char>& in, ChunkWriter& writer) {
    switch (transform) {
        case LUMINA_IDENTITY:
            writer.append(in.data(), in.size());
            return true;
        case LUMINA_PLANE2:
            return inverse_plane(in, 2, writer);
        case LUMINA_PLANE4:
            return inverse_plane(in, 4, writer);
        case LUMINA_PLANE8:
            return inverse_plane(in, 8, writer);
        case LUMINA_Q4_0:
            return inverse_q4_0(in, writer);
        case LUMINA_Q4_1:
            return inverse_q4_1(in, writer);
        case LUMINA_Q5_0:
            return inverse_q5_0(in, writer);
        case LUMINA_Q5_1:
            return inverse_q5_1(in, writer);
        case LUMINA_Q8_0:
            return inverse_q8_0(in, writer);
        case LUMINA_Q8_1:
            return inverse_q8_1(in, writer);
        case LUMINA_Q4_K:
            return inverse_q4_k(in, writer);
        case LUMINA_Q6_K:
            return inverse_q6_k(in, writer);
        default:
            return false;
    }
}

struct LuminaSegment {
    uint32_t transform;
    uint64_t bytes;
};

bool read_container_header(std::ifstream& file,
                           uint64_t* orig_size,
                           std::vector<LuminaSegment>* segments,
                           std::string* error) {
    char magic[4];
    if (!read_native(file, magic, sizeof(magic)) || std::memcmp(magic, LUMINA_MAGIC, 4) != 0) {
        if (error != nullptr) {
            *error = "not a Lumina compressed file";
        }
        return false;
    }

    uint32_t version  = 0;
    uint32_t flags    = 0;
    uint64_t size     = 0;
    uint32_t n_seg    = 0;
    uint32_t reserved = 0;
    if (!read_native(file, &version, sizeof(version)) ||
        !read_native(file, &flags, sizeof(flags)) ||
        !read_native(file, &size, sizeof(size)) ||
        !read_native(file, &n_seg, sizeof(n_seg)) ||
        !read_native(file, &reserved, sizeof(reserved))) {
        if (error != nullptr) {
            *error = "truncated Lumina container header";
        }
        return false;
    }
    if (version != LUMINA_VERSION) {
        if (error != nullptr) {
            *error = "unsupported Lumina container version " + std::to_string(version);
        }
        return false;
    }
    if (n_seg > (1u << 24)) {
        if (error != nullptr) {
            *error = "Lumina container declares an unreasonable segment count";
        }
        return false;
    }

    std::vector<LuminaSegment> parsed(n_seg);
    uint64_t total = 0;
    for (uint32_t i = 0; i < n_seg; ++i) {
        uint32_t transform = 0;
        uint32_t pad       = 0;
        uint64_t bytes     = 0;
        if (!read_native(file, &transform, sizeof(transform)) ||
            !read_native(file, &pad, sizeof(pad)) ||
            !read_native(file, &bytes, sizeof(bytes))) {
            if (error != nullptr) {
                *error = "truncated Lumina segment table";
            }
            return false;
        }
        parsed[i] = { transform, bytes };
        total += bytes;
    }
    if (total != size) {
        if (error != nullptr) {
            *error = "Lumina segment sizes do not add up to the original file size";
        }
        return false;
    }

    *orig_size = size;
    *segments  = std::move(parsed);
    return true;
}

bool decompress_segments(std::ifstream& input,
                         const std::vector<LuminaSegment>& segments,
                         ChunkSink& sink,
                         const std::string& src,
                         std::string* error) {
    LuminaInflater inflater(input);
    if (!inflater.ok()) {
        if (error != nullptr) {
            *error = "failed to initialize the DEFLATE decoder";
        }
        return false;
    }

    ChunkWriter writer(sink);
    std::vector<unsigned char> buffer;
    uint64_t written = 0;
    for (const LuminaSegment& segment : segments) {
        if (segment.bytes == 0) {
            continue;
        }
        try {
            buffer.resize(static_cast<size_t>(segment.bytes));
        } catch (const std::exception&) {
            if (error != nullptr) {
                *error = "out of memory while decompressing '" + src + "'";
            }
            return false;
        }
        if (!inflater.read(buffer.data(), buffer.size())) {
            if (error != nullptr) {
                *error = "truncated or corrupt Lumina DEFLATE stream";
            }
            return false;
        }
        if (!inverse_segment(segment.transform, buffer, writer)) {
            if (error != nullptr) {
                *error = "invalid Lumina segment transform";
            }
            return false;
        }
        written += segment.bytes;
    }

    if (!writer.flush()) {
        if (error != nullptr) {
            *error = "failed to write the decompressed model";
        }
        return false;
    }
    return true;
}

bool decompress_file(const std::string& src, const std::string& dst, std::string* error) {
    std::ifstream input(std::filesystem::u8path(src), std::ios::binary);
    if (!input.is_open()) {
        if (error != nullptr) {
            *error = "cannot open '" + src + "'";
        }
        return false;
    }

    uint64_t orig_size = 0;
    std::vector<LuminaSegment> segments;
    if (!read_container_header(input, &orig_size, &segments, error)) {
        return false;
    }

    std::ofstream output(std::filesystem::u8path(dst), std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
        if (error != nullptr) {
            *error = "cannot write temporary file '" + dst + "'";
        }
        return false;
    }

    FileChunkSink sink(output);
    if (!decompress_segments(input, segments, sink, src, error) || !output.good()) {
        if (error != nullptr && error->empty()) {
            *error = "failed to write the decompressed model";
        }
        return false;
    }
    output.close();
    (void)orig_size;  // the validated segment table already sums to orig_size
    return true;
}

bool decompress_to_memory(const std::string& src, std::vector<unsigned char>& out, std::string* error) {
    std::ifstream input(std::filesystem::u8path(src), std::ios::binary);
    if (!input.is_open()) {
        if (error != nullptr) {
            *error = "cannot open '" + src + "'";
        }
        return false;
    }

    uint64_t orig_size = 0;
    std::vector<LuminaSegment> segments;
    if (!read_container_header(input, &orig_size, &segments, error)) {
        return false;
    }
    if (orig_size > static_cast<uint64_t>(SIZE_MAX)) {
        if (error != nullptr) {
            *error = "Lumina container is too large to decode into memory";
        }
        return false;
    }

    MemoryChunkSink sink(out, orig_size);
    if (!decompress_segments(input, segments, sink, src, error) || !sink.complete()) {
        if (error != nullptr && error->empty()) {
            *error = "decompressed size mismatch";
        }
        out.clear();
        return false;
    }
    return true;
}

std::string temp_path_for(const std::string& path) {
    std::error_code error;
    const auto source = std::filesystem::u8path(path);
    const auto size   = std::filesystem::file_size(source, error);
    const auto mtime  = std::filesystem::last_write_time(source, error);
    const uint64_t hash = fnv1a(path + ":" + std::to_string(size) + ":" +
                                std::to_string(static_cast<long long>(mtime.time_since_epoch().count())));

    std::filesystem::path directory;
    try {
        directory = std::filesystem::temp_directory_path();
    } catch (const std::exception&) {
        directory = source.parent_path();
    }

    std::string extension;
    if (ends_with(path, ".lumina")) {
        const std::string stripped = path.substr(0, path.size() - std::string(".lumina").size());
        extension                  = std::filesystem::u8path(stripped).extension().string();
    }
    return (directory / ("lumina-" + std::to_string(hash) + extension)).string();
}

// ---------------------------------------------------------------------------
// Packing (writing a Lumina container)
// ---------------------------------------------------------------------------

constexpr int MZ_FINISH_ = 4;

// Inverse of inverse_plane(): interleaved rows -> `width` byte planes.
bool forward_plane(const unsigned char* in, size_t n, size_t width, std::vector<unsigned char>& out) {
    if (width == 0 || n % width != 0) {
        return false;
    }
    const size_t rows = n / width;
    out.resize(n);
    for (size_t i = 0; i < rows; ++i) {
        for (size_t j = 0; j < width; ++j) {
            out[j * rows + i] = in[i * width + j];
        }
    }
    return true;
}

// Inverse of rebuild_nibbles(): low-nibble plane followed by high-nibble plane.
void forward_nibbles(const unsigned char* in, size_t nb, size_t cols, std::vector<unsigned char>& out) {
    const size_t half = cols / 2;
    out.resize(nb * cols);
    unsigned char* lo = out.data();
    unsigned char* hi = out.data() + nb * half;
    for (size_t i = 0; i < nb; ++i) {
        const unsigned char* block = in + i * cols;
        for (size_t k = 0; k < half; ++k) {
            const unsigned char a = block[2 * k];
            const unsigned char b = block[2 * k + 1];
            lo[i * half + k] = static_cast<unsigned char>((a & 0x0F) | ((b & 0x0F) << 4));
            hi[i * half + k] = static_cast<unsigned char>((a >> 4) | ((b >> 4) << 4));
        }
    }
}

// Copies a `cols`-byte field out of every `block_size`-byte struct into a dense buffer.
void gather_field(const unsigned char* base, size_t nb, size_t block_size, size_t offset, size_t cols,
                  std::vector<unsigned char>& out) {
    out.resize(nb * cols);
    for (size_t i = 0; i < nb; ++i) {
        std::memcpy(out.data() + i * cols, base + i * block_size + offset, cols);
    }
}

bool forward_segment(uint32_t transform, const std::vector<unsigned char>& in, std::vector<unsigned char>& out) {
    out.clear();
    switch (transform) {
        case LUMINA_IDENTITY:
            out = in;
            return true;
        case LUMINA_PLANE2:
            return forward_plane(in.data(), in.size(), 2, out);
        case LUMINA_PLANE4:
            return forward_plane(in.data(), in.size(), 4, out);
        case LUMINA_PLANE8:
            return forward_plane(in.data(), in.size(), 8, out);
        default:
            break;
    }

    size_t block_size = 0;
    switch (transform) {
        case LUMINA_Q4_0: block_size = 18; break;
        case LUMINA_Q4_1: block_size = 20; break;
        case LUMINA_Q5_0: block_size = 22; break;
        case LUMINA_Q5_1: block_size = 24; break;
        case LUMINA_Q8_0: block_size = 34; break;
        case LUMINA_Q8_1: block_size = 36; break;
        case LUMINA_Q4_K: block_size = 144; break;
        case LUMINA_Q6_K: block_size = 210; break;
        default: return false;
    }
    if (in.size() % block_size != 0) {
        return false;
    }
    const size_t nb         = in.size() / block_size;
    const unsigned char* a  = in.data();

    auto emit_plane = [&](size_t offset, size_t cols, size_t width) -> bool {
        std::vector<unsigned char> field;
        gather_field(a, nb, block_size, offset, cols, field);
        std::vector<unsigned char> part;
        if (!forward_plane(field.data(), field.size(), width, part)) {
            return false;
        }
        out.insert(out.end(), part.begin(), part.end());
        return true;
    };
    auto emit_raw = [&](size_t offset, size_t cols) {
        std::vector<unsigned char> field;
        gather_field(a, nb, block_size, offset, cols, field);
        out.insert(out.end(), field.begin(), field.end());
    };
    auto emit_nibbles = [&](size_t offset, size_t cols) {
        std::vector<unsigned char> field;
        gather_field(a, nb, block_size, offset, cols, field);
        std::vector<unsigned char> part;
        forward_nibbles(field.data(), nb, cols, part);
        out.insert(out.end(), part.begin(), part.end());
    };

    switch (transform) {
        case LUMINA_Q4_0:
            emit_plane(0, 2, 2);
            emit_nibbles(2, 16);
            break;
        case LUMINA_Q4_1:
            emit_plane(0, 2, 2);
            emit_plane(2, 2, 2);
            emit_nibbles(4, 16);
            break;
        case LUMINA_Q5_0:
            emit_plane(0, 2, 2);
            emit_raw(2, 4);
            emit_nibbles(6, 16);
            break;
        case LUMINA_Q5_1:
            emit_plane(0, 2, 2);
            emit_plane(2, 2, 2);
            emit_raw(4, 4);
            emit_nibbles(8, 16);
            break;
        case LUMINA_Q8_0:
            emit_plane(0, 2, 2);
            emit_raw(2, 32);
            break;
        case LUMINA_Q8_1:
            emit_plane(0, 2, 2);
            emit_plane(2, 2, 2);
            emit_raw(4, 32);
            break;
        case LUMINA_Q4_K:
            emit_plane(0, 2, 2);
            emit_plane(2, 2, 2);
            emit_raw(4, 12);
            emit_nibbles(16, 128);
            break;
        case LUMINA_Q6_K:
            emit_nibbles(0, 128);
            emit_raw(128, 64);
            emit_raw(192, 16);
            emit_plane(208, 2, 2);
            break;
        default:
            return false;
    }
    return true;
}

struct LuminaTypeInfo {
    int64_t block;
    int64_t type_size;
    uint32_t transform;
};

bool lumina_type_info(uint32_t type, LuminaTypeInfo& info) {
    switch (type) {
        case 0:  info = { 1, 4, LUMINA_PLANE4 }; return true;   // F32
        case 1:  info = { 1, 2, LUMINA_PLANE2 }; return true;   // F16
        case 2:  info = { 32, 18, LUMINA_Q4_0 }; return true;   // Q4_0
        case 3:  info = { 32, 20, LUMINA_Q4_1 }; return true;   // Q4_1
        case 6:  info = { 32, 22, LUMINA_Q5_0 }; return true;   // Q5_0
        case 7:  info = { 32, 24, LUMINA_Q5_1 }; return true;   // Q5_1
        case 8:  info = { 32, 34, LUMINA_Q8_0 }; return true;   // Q8_0
        case 9:  info = { 32, 36, LUMINA_Q8_1 }; return true;   // Q8_1
        case 12: info = { 256, 144, LUMINA_Q4_K }; return true; // Q4_K
        case 14: info = { 256, 210, LUMINA_Q6_K }; return true; // Q6_K
        case 28: info = { 1, 8, LUMINA_PLANE8 }; return true;   // F64
        case 30: info = { 1, 2, LUMINA_PLANE2 }; return true;   // BF16
        default: return false;
    }
}

bool read_u32(std::ifstream& f, uint32_t& v) { return read_native(f, &v, sizeof(v)); }
bool read_u64(std::ifstream& f, uint64_t& v) { return read_native(f, &v, sizeof(v)); }

bool read_gguf_string(std::ifstream& f, std::string& out) {
    uint64_t n = 0;
    if (!read_u64(f, n) || n > (1ull << 30)) {
        return false;
    }
    out.resize(static_cast<size_t>(n));
    if (n == 0) {
        return true;
    }
    return read_native(f, out.data(), static_cast<size_t>(n));
}

bool skip_gguf_value(std::ifstream& f, uint32_t type) {
    switch (type) {
        case 0: case 1: case 7: {
            char c;
            return read_native(f, &c, 1);
        }
        case 2: case 3: {
            char c[2];
            return read_native(f, c, 2);
        }
        case 4: case 5: case 6: {
            char c[4];
            return read_native(f, c, 4);
        }
        case 8: {
            std::string s;
            return read_gguf_string(f, s);
        }
        case 9: {
            uint32_t elem = 0;
            uint64_t count = 0;
            if (!read_u32(f, elem) || !read_u64(f, count) || count > (1ull << 30)) {
                return false;
            }
            for (uint64_t i = 0; i < count; ++i) {
                if (!skip_gguf_value(f, elem)) {
                    return false;
                }
            }
            return true;
        }
        case 10: case 11: case 12: {
            char c[8];
            return read_native(f, c, 8);
        }
        default:
            return false;
    }
}

struct LuminaGgufTensor {
    uint64_t offset;
    uint64_t elements;
    uint32_t type;
};

bool parse_gguf_layout(std::ifstream& f, uint64_t file_size, uint64_t& data_offset, std::vector<LuminaGgufTensor>& tensors) {
    char magic[4];
    if (!read_native(f, magic, 4) || std::memcmp(magic, "GGUF", 4) != 0) {
        return false;
    }
    uint32_t version = 0;
    uint64_t n_tensors = 0;
    uint64_t n_kv = 0;
    if (!read_u32(f, version) || !read_u64(f, n_tensors) || !read_u64(f, n_kv)) {
        return false;
    }
    if (version != 3 || n_tensors > (1ull << 24) || n_kv > (1ull << 24)) {
        return false;
    }
    uint64_t alignment = 32;
    for (uint64_t i = 0; i < n_kv; ++i) {
        std::string key;
        uint32_t type = 0;
        if (!read_gguf_string(f, key) || !read_u32(f, type)) {
            return false;
        }
        if (key == "general.alignment" && type == 4) {
            uint32_t value = 0;
            if (!read_u32(f, value)) {
                return false;
            }
            alignment = value == 0 ? 32 : value;
        } else if (!skip_gguf_value(f, type)) {
            return false;
        }
    }
    tensors.clear();
    tensors.reserve(static_cast<size_t>(n_tensors));
    for (uint64_t i = 0; i < n_tensors; ++i) {
        std::string name;
        uint32_t nd = 0;
        if (!read_gguf_string(f, name) || !read_u32(f, nd) || nd > 4) {
            return false;
        }
        uint64_t elements = 1;
        for (uint32_t d = 0; d < nd; ++d) {
            uint64_t dim = 0;
            if (!read_u64(f, dim)) {
                return false;
            }
            elements *= dim;
        }
        uint32_t type = 0;
        uint64_t offset = 0;
        if (!read_u32(f, type) || !read_u64(f, offset)) {
            return false;
        }
        tensors.push_back({ offset, elements, type });
    }
    const uint64_t pos = static_cast<uint64_t>(f.tellg());
    data_offset = (pos + alignment - 1) / alignment * alignment;
    if (data_offset > file_size) {
        return false;
    }
    std::sort(tensors.begin(), tensors.end(), [](const LuminaGgufTensor& a, const LuminaGgufTensor& b) {
        return a.offset < b.offset;
    });
    return true;
}

// Minimally parses the safetensors header to recover each tensor's byte span and
// dtype width.  Only the fields needed for the reversible plane transform are read.
bool parse_safetensors_layout(std::ifstream& f, uint64_t file_size,
                              uint64_t& data_offset,
                              std::vector<std::pair<uint64_t, uint64_t>>& offsets,
                              std::vector<size_t>& widths) {
    uint64_t header_size = 0;
    if (!read_u64(f, header_size) || header_size == 0 || header_size > (1ull << 30)) {
        return false;
    }
    std::string header(static_cast<size_t>(header_size), '\0');
    if (!read_native(f, header.data(), header.size())) {
        return false;
    }
    size_t pos = 0;
    const size_t n = header.size();
    auto skip_ws = [&]() { while (pos < n && (header[pos] == ' ' || header[pos] == '\n' || header[pos] == '\r' || header[pos] == '\t')) ++pos; };
    auto read_json_string = [&](std::string& out) -> bool {
        if (pos >= n || header[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < n) {
            char c = header[pos++];
            if (c == '\\') {
                if (pos >= n) return false;
                char e = header[pos++];
                out.push_back(e == 'n' ? '\n' : e == 't' ? '\t' : e);
            } else if (c == '"') {
                return true;
            } else {
                out.push_back(c);
            }
        }
        return false;
    };
    skip_ws();
    if (pos >= n || header[pos] != '{') return false;
    ++pos;
    while (true) {
        skip_ws();
        if (pos < n && header[pos] == ',') { ++pos; skip_ws(); }
        if (pos >= n || header[pos] == '}') break;
        std::string name;
        if (!read_json_string(name)) return false;
        skip_ws();
        if (pos >= n || header[pos] != ':') return false;
        ++pos;
        skip_ws();
        if (pos >= n || header[pos] != '{') return false;
        const size_t obj_start = pos;
        int depth = 0;
        while (pos < n) {
            if (header[pos] == '{') ++depth;
            else if (header[pos] == '}') { --depth; if (depth == 0) { ++pos; break; } }
            ++pos;
        }
        if (depth != 0) return false;
        const std::string obj = header.substr(obj_start, pos - obj_start);
        if (name == "__metadata__") continue;
        const size_t dtype_at = obj.find("\"dtype\"");
        const size_t off_at = obj.find("\"data_offsets\"");
        if (dtype_at == std::string::npos || off_at == std::string::npos) return false;
        const size_t dq = obj.find('"', obj.find(':', dtype_at) + 1);
        const size_t dqe = obj.find('"', dq + 1);
        if (dq == std::string::npos || dqe == std::string::npos) return false;
        const std::string dtype = obj.substr(dq + 1, dqe - dq - 1);
        size_t width = 0;
        if (dtype == "F16" || dtype == "BF16") width = 2;
        else if (dtype == "F32") width = 4;
        else if (dtype == "F64") width = 8;
        const size_t lb = obj.find('[', off_at);
        const size_t comma = obj.find(',', lb);
        const size_t rb = obj.find(']', comma);
        if (lb == std::string::npos || comma == std::string::npos || rb == std::string::npos) return false;
        uint64_t start = std::strtoull(obj.c_str() + lb + 1, nullptr, 10);
        uint64_t end = std::strtoull(obj.c_str() + comma + 1, nullptr, 10);
        offsets.emplace_back(start, end);
        widths.push_back(width);
    }
    data_offset = 8 + header_size;
    if (data_offset > file_size) return false;
    return true;
}

class LuminaDeflater {
public:
    explicit LuminaDeflater(std::ofstream& output, int level) : output_(output) {
        out_buf_.resize(1 << 20);
        std::memset(&stream_, 0, sizeof(stream_));
        if (mz_deflateInit(&stream_, level) == MZ_OK_) {
            ok_ = true;
        }
    }

    ~LuminaDeflater() {
        if (ok_) {
            mz_deflateEnd(&stream_);
        }
    }

    bool ok() const { return ok_; }

    bool write(const unsigned char* data, size_t bytes) {
        if (!ok_) return false;
        size_t consumed = 0;
        while (consumed < bytes) {
            if (stream_.avail_in == 0) {
                const size_t chunk = std::min<size_t>(bytes - consumed, UINT_MAX);
                stream_.next_in = const_cast<unsigned char*>(data + consumed);
                stream_.avail_in = static_cast<unsigned int>(chunk);
                consumed += chunk;
            }
            for (;;) {
                stream_.next_out  = out_buf_.data();
                stream_.avail_out = static_cast<unsigned int>(out_buf_.size());
                const int ret = mz_deflate(&stream_, MZ_NO_FLUSH_);
                if (ret != MZ_OK_ && ret != MZ_BUF_ERROR_) {
                    return false;
                }
                const size_t produced = out_buf_.size() - stream_.avail_out;
                if (produced > 0) {
                    output_.write(reinterpret_cast<const char*>(out_buf_.data()), static_cast<std::streamsize>(produced));
                }
                if (stream_.avail_out != 0) break;
            }
        }
        return output_.good();
    }

    bool finish() {
        if (!ok_) return false;
        for (;;) {
            stream_.next_out  = out_buf_.data();
            stream_.avail_out = static_cast<unsigned int>(out_buf_.size());
            const int ret = mz_deflate(&stream_, MZ_FINISH_);
            const size_t produced = out_buf_.size() - stream_.avail_out;
            if (produced > 0) {
                output_.write(reinterpret_cast<const char*>(out_buf_.data()), static_cast<std::streamsize>(produced));
            }
            if (ret == MZ_STREAM_END_) break;
            if (ret != MZ_OK_) return false;
        }
        return output_.good();
    }

private:
    std::ofstream& output_;
    lumina_mz_stream stream_{};
    std::vector<unsigned char> out_buf_;
    bool ok_ = false;
};

bool gguf_segment(uint32_t type, uint64_t elements, uint64_t span, uint32_t& transform, uint64_t& block_bytes) {
    LuminaTypeInfo info{};
    if (!lumina_type_info(type, info)) return false;
    if (info.block != 1 && elements % static_cast<uint64_t>(info.block) != 0) return false;
    const uint64_t bytes = (elements / static_cast<uint64_t>(info.block)) * static_cast<uint64_t>(info.type_size);
    if (bytes == 0 || bytes > span) return false;
    transform   = info.transform;
    block_bytes = bytes;
    return true;
}

bool write_container(const std::string& src, const std::string& dst, int level, std::string* error) {
    std::ifstream input(std::filesystem::u8path(src), std::ios::binary);
    if (!input.is_open()) {
        if (error) *error = "cannot open '" + src + "'";
        return false;
    }
    input.seekg(0, std::ios::end);
    const uint64_t orig_size = static_cast<uint64_t>(input.tellg());
    input.seekg(0, std::ios::beg);

    char head[8] = { 0 };
    input.read(head, sizeof(head));
    const size_t head_got = static_cast<size_t>(input.gcount());
    input.clear();
    input.seekg(0, std::ios::beg);

    std::vector<std::pair<uint32_t, uint64_t>> plan;
    bool planned = false;
    if (head_got >= 4 && std::memcmp(head, "GGUF", 4) == 0) {
        uint64_t data_offset = 0;
        std::vector<LuminaGgufTensor> tensors;
        if (parse_gguf_layout(input, orig_size, data_offset, tensors)) {
            if (data_offset > 0) plan.emplace_back(LUMINA_IDENTITY, data_offset);
            uint64_t position = data_offset;
            bool layout_ok = true;
            for (size_t i = 0; i < tensors.size(); ++i) {
                const uint64_t start = data_offset + tensors[i].offset;
                const uint64_t end   = (i + 1 < tensors.size()) ? data_offset + tensors[i + 1].offset : orig_size;
                if (start < position || end < start) { layout_ok = false; break; }
                if (start > position) plan.emplace_back(LUMINA_IDENTITY, start - position);
                uint32_t transform = LUMINA_IDENTITY;
                uint64_t block_bytes = 0;
                if (gguf_segment(tensors[i].type, tensors[i].elements, end - start, transform, block_bytes)) {
                    plan.emplace_back(transform, block_bytes);
                    if (end - start > block_bytes) plan.emplace_back(LUMINA_IDENTITY, end - start - block_bytes);
                } else {
                    plan.emplace_back(LUMINA_IDENTITY, end - start);
                }
                position = end;
            }
            if (layout_ok) {
                if (position < orig_size) plan.emplace_back(LUMINA_IDENTITY, orig_size - position);
                planned = !plan.empty();
            } else {
                plan.clear();
            }
        }
        input.clear();
        input.seekg(0, std::ios::beg);
    }
    if (!planned && head_got >= 8) {
        uint64_t data_offset = 0;
        std::vector<std::pair<uint64_t, uint64_t>> offsets;
        std::vector<size_t> widths;
        if (parse_safetensors_layout(input, orig_size, data_offset, offsets, widths)) {
            std::vector<size_t> order(offsets.size());
            for (size_t i = 0; i < order.size(); ++i) order[i] = i;
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return offsets[a].first < offsets[b].first; });
            if (data_offset > 0) plan.emplace_back(LUMINA_IDENTITY, data_offset);
            uint64_t position = data_offset;
            bool layout_ok = true;
            for (size_t idx : order) {
                const uint64_t abs_start = data_offset + offsets[idx].first;
                const uint64_t abs_end   = data_offset + offsets[idx].second;
                if (abs_start < position || abs_end < abs_start) { layout_ok = false; break; }
                if (abs_start > position) plan.emplace_back(LUMINA_IDENTITY, abs_start - position);
                const uint64_t length = abs_end - abs_start;
                const size_t width = widths[idx];
                if (width != 0 && length % width == 0) {
                    const uint32_t transform = width == 2 ? LUMINA_PLANE2 : width == 4 ? LUMINA_PLANE4 : LUMINA_PLANE8;
                    plan.emplace_back(transform, length);
                } else {
                    plan.emplace_back(LUMINA_IDENTITY, length);
                }
                position = abs_end;
            }
            if (layout_ok) {
                if (position < orig_size) plan.emplace_back(LUMINA_IDENTITY, orig_size - position);
                planned = !plan.empty();
            } else {
                plan.clear();
            }
        }
        input.clear();
        input.seekg(0, std::ios::beg);
    }
    if (!planned) {
        plan.emplace_back(LUMINA_IDENTITY, orig_size);
    }

    uint64_t total = 0;
    for (const auto& seg : plan) total += seg.second;
    if (total != orig_size) {
        if (error) *error = "internal error: Lumina segment plan does not cover the input";
        return false;
    }

    std::ofstream output(std::filesystem::u8path(dst), std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
        if (error) *error = "cannot write '" + dst + "'";
        return false;
    }

    const uint32_t version = LUMINA_VERSION;
    const uint32_t flags = 0;
    const uint32_t n_seg = static_cast<uint32_t>(plan.size());
    const uint32_t reserved = 0;
    output.write(LUMINA_MAGIC, 4);
    output.write(reinterpret_cast<const char*>(&version), sizeof(version));
    output.write(reinterpret_cast<const char*>(&flags), sizeof(flags));
    output.write(reinterpret_cast<const char*>(&orig_size), sizeof(orig_size));
    output.write(reinterpret_cast<const char*>(&n_seg), sizeof(n_seg));
    output.write(reinterpret_cast<const char*>(&reserved), sizeof(reserved));
    for (const auto& seg : plan) {
        const uint32_t transform = seg.first;
        const uint32_t pad = 0;
        const uint64_t bytes = seg.second;
        output.write(reinterpret_cast<const char*>(&transform), sizeof(transform));
        output.write(reinterpret_cast<const char*>(&pad), sizeof(pad));
        output.write(reinterpret_cast<const char*>(&bytes), sizeof(bytes));
    }

    LuminaDeflater deflater(output, level);
    if (!deflater.ok()) {
        if (error) *error = "failed to initialize the DEFLATE encoder";
        return false;
    }

    input.seekg(0, std::ios::beg);
    std::vector<unsigned char> buffer;
    std::vector<unsigned char> transformed;
    for (const auto& seg : plan) {
        if (seg.second == 0) continue;
        buffer.resize(static_cast<size_t>(seg.second));
        if (!read_native(input, buffer.data(), buffer.size())) {
            if (error) *error = "unexpected EOF while reading '" + src + "'";
            return false;
        }
        const unsigned char* stream = buffer.data();
        size_t stream_bytes = buffer.size();
        if (seg.first != LUMINA_IDENTITY) {
            if (!forward_segment(seg.first, buffer, transformed)) {
                if (error) *error = "invalid Lumina segment transform";
                return false;
            }
            stream = transformed.data();
            stream_bytes = transformed.size();
        }
        if (!deflater.write(stream, stream_bytes)) {
            if (error) *error = "failed while writing the compressed stream";
            return false;
        }
    }
    if (!deflater.finish() || !output.good()) {
        if (error) *error = "failed to finalize '" + dst + "'";
        return false;
    }
    return true;
}

}  // namespace

bool lumina_compress_file(const std::string& src, const std::string& dst, int level, std::string* error) {
    try {
        return write_container(src, dst, level < 0 ? 0 : (level > 9 ? 9 : level), error);
    } catch (const std::exception& e) {
        if (error) *error = std::string("failed to compress '") + src + "': " + e.what();
        return false;
    }
}

bool lumina_compress_file_default(const std::string& src, int level, std::string* error) {
    return lumina_compress_file(src, src + ".lumina", level, error);
}

bool lumina_load_to_memory(const std::string& path, std::vector<uint8_t>& out, std::string* error) {
    try {
        return decompress_to_memory(path, out, error);
    } catch (const std::bad_alloc&) {
        out.clear();
        if (error != nullptr) {
            *error = "out of memory while decompressing '" + path + "'";
        }
        return false;
    } catch (const std::exception& e) {
        out.clear();
        if (error != nullptr) {
            *error = std::string("failed to decompress '") + path + "': " + e.what();
        }
        return false;
    }
}

bool lumina_is_compressed_file(const std::string& path) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    char magic[4] = { 0 };
    file.read(magic, sizeof(magic));
    return file.gcount() == static_cast<std::streamsize>(sizeof(magic)) &&
           std::memcmp(magic, LUMINA_MAGIC, 4) == 0;
}

std::string lumina_resolve_path(const std::string& path, std::string* error) {
    if (!lumina_is_compressed_file(path)) {
        return path;
    }

    // Read the header once so the cached temporary file can be validated.
    uint64_t orig_size = 0;
    std::vector<LuminaSegment> segments;
    {
        std::ifstream input(std::filesystem::u8path(path), std::ios::binary);
        if (!input.is_open()) {
            if (error != nullptr) {
                *error = "cannot open '" + path + "'";
            }
            return std::string();
        }
        if (!read_container_header(input, &orig_size, &segments, error)) {
            return std::string();
        }
    }

    const std::string temp = temp_path_for(path);
    std::error_code fs_error;
    if (std::filesystem::exists(temp, fs_error) && !fs_error) {
        const auto size = std::filesystem::file_size(temp, fs_error);
        if (!fs_error && size == orig_size) {
            LOG_INFO("reusing decompressed model %s", temp.c_str());
            return temp;
        }
    }

    LOG_INFO("decompressing lossless Lumina container %s -> %s", path.c_str(), temp.c_str());
    if (!decompress_file(path, temp, error)) {
        std::filesystem::remove(temp, fs_error);
        return std::string();
    }
    return temp;
}
