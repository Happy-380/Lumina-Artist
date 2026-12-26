#!/usr/bin/env python3
# ---------------------------------------------------------------------------
# Lumina lossless model packer (container v3)
#
#   Shrinks a model file WITHOUT quantization and WITHOUT pruning.
#
# By default the packer writes `<input>.lumina`, i.e. `A.gguf` ->
# `A.gguf.lumina`, so the original model stays untouched and the two are easy
# to tell apart.  stable-diffusion.cpp detects the container by its `LGGC`
# magic and loads either name transparently.
#
# It never changes a single weight value: decompression rebuilds the original
# file byte for byte.  The pipeline is a reversible, ggml-type aware
# de-interleaving followed by a single DEFLATE stream:
#
#   * 16/32/64-bit floats (F16 / BF16 / F32 / F64): byte-plane split, so the
#     exponent-heavy bytes stop being interleaved with the noisy mantissa.
#   * Legacy quants (Q4_0/Q4_1/Q5_0/Q5_1/Q8_0/Q8_1): the fp16 scale (and
#     offset) bytes are split from the packed weights, and 4-bit weights are
#     de-interleaved into even/odd nibble planes.
#   * Q4_K / Q6_K: the same idea for the k-quant layout.
#   * Every other ggml type (and non-GGUF files) is stored verbatim.
#
# Container layout (little endian):
#
#   char   magic[4]     = "LGGC"
#   u32    version      = 3
#   u32    flags        = 0
#   u64    orig_size    total size of the original file
#   u32    n_segments
#   u32    reserved
#   { u32 transform; u32 reserved; u64 nbytes } * n_segments
#   <zlib stream: transformed segments concatenated>
#
# Each segment is a reversible permutation of `nbytes` original bytes, so the
# sum of all segment sizes equals `orig_size`.
# ---------------------------------------------------------------------------
import os
import json
import struct
import sys
import zlib

import numpy as np

MAGIC = b"LGGC"
VERSION = 3

# Segment transforms (must match src/model_io/lumina_io.cpp).
T_IDENTITY = 0
T_PLANE2 = 1
T_PLANE4 = 2
T_PLANE8 = 3
T_Q4_0 = 4
T_Q4_1 = 5
T_Q5_0 = 6
T_Q5_1 = 7
T_Q8_0 = 8
T_Q8_1 = 9
T_Q4_K = 10
T_Q6_K = 11

# ggml type ids.
GGML_TYPE_F32 = 0
GGML_TYPE_F16 = 1
GGML_TYPE_Q4_0 = 2
GGML_TYPE_Q4_1 = 3
GGML_TYPE_Q5_0 = 6
GGML_TYPE_Q5_1 = 7
GGML_TYPE_Q8_0 = 8
GGML_TYPE_Q8_1 = 9
GGML_TYPE_Q4_K = 12
GGML_TYPE_Q6_K = 14
GGML_TYPE_F64 = 28
GGML_TYPE_BF16 = 30

# type -> (block_size, type_size, transform)
TYPE_INFO = {
    GGML_TYPE_F32: (1, 4, T_PLANE4),
    GGML_TYPE_F16: (1, 2, T_PLANE2),
    GGML_TYPE_BF16: (1, 2, T_PLANE2),
    GGML_TYPE_F64: (1, 8, T_PLANE8),
    GGML_TYPE_Q4_0: (32, 18, T_Q4_0),
    GGML_TYPE_Q4_1: (32, 20, T_Q4_1),
    GGML_TYPE_Q5_0: (32, 22, T_Q5_0),
    GGML_TYPE_Q5_1: (32, 24, T_Q5_1),
    GGML_TYPE_Q8_0: (32, 34, T_Q8_0),
    GGML_TYPE_Q8_1: (32, 36, T_Q8_1),
    GGML_TYPE_Q4_K: (256, 144, T_Q4_K),
    GGML_TYPE_Q6_K: (256, 210, T_Q6_K),
}

# transform -> block byte size (for slicing during the forward pass)
TRANSFORM_BLOCK = {
    T_Q4_0: 18, T_Q4_1: 20, T_Q5_0: 22, T_Q5_1: 24,
    T_Q8_0: 34, T_Q8_1: 36, T_Q4_K: 144, T_Q6_K: 210,
}


def read_string(f):
    n = struct.unpack("<Q", f.read(8))[0]
    return f.read(n).decode("utf-8", errors="replace")


def skip_value(f, t):
    if t in (0, 1, 7):
        f.read(1)
    elif t in (2, 3):
        f.read(2)
    elif t in (4, 5, 6):
        f.read(4)
    elif t == 8:
        read_string(f)
    elif t == 9:
        et = struct.unpack("<I", f.read(4))[0]
        n = struct.unpack("<Q", f.read(8))[0]
        for _ in range(n):
            skip_value(f, et)
    elif t in (10, 11, 12):
        f.read(8)
    else:
        raise ValueError("unknown gguf type %d" % t)


def parse_gguf(f):
    """Return (data_offset, tensors), where tensors are (name, type, off, dims)."""
    f.seek(0)
    magic = f.read(4)
    if magic == MAGIC:
        raise ValueError("input is already a Lumina compressed file")
    if magic != b"GGUF":
        raise ValueError("not a GGUF file (magic=%r)" % magic)
    version = struct.unpack("<I", f.read(4))[0]
    if version != 3:
        raise ValueError("unsupported GGUF version %d" % version)
    n_tensors = struct.unpack("<Q", f.read(8))[0]
    n_kv = struct.unpack("<Q", f.read(8))[0]
    alignment = 32
    for _ in range(n_kv):
        key = read_string(f)
        t = struct.unpack("<I", f.read(4))[0]
        if key == "general.alignment" and t == 4:
            alignment = struct.unpack("<I", f.read(4))[0]
        else:
            skip_value(f, t)
    tensors = []
    for _ in range(n_tensors):
        name = read_string(f)
        nd = struct.unpack("<I", f.read(4))[0]
        dims = [struct.unpack("<Q", f.read(8))[0] for _ in range(nd)]
        tt = struct.unpack("<I", f.read(4))[0]
        off = struct.unpack("<Q", f.read(8))[0]
        tensors.append((name, tt, off, dims))
    pos = f.tell()
    if n_tensors > 0:
        pos = (pos + alignment - 1) // alignment * alignment
    return pos, tensors


SAFETENSORS_DTYPE = {"F16": 2, "BF16": 2, "F32": 4, "F64": 8}
PLANE_FOR_WIDTH = {2: T_PLANE2, 4: T_PLANE4, 8: T_PLANE8}


def parse_safetensors(f):
    """Return (data_offset, tensors) where tensors are (dtype, start, end), or None."""
    f.seek(0)
    raw = f.read(8)
    if len(raw) != 8:
        return None
    header_size = struct.unpack("<Q", raw)[0]
    if header_size <= 0 or header_size > (1 << 30):
        return None
    header = f.read(header_size)
    if len(header) != header_size:
        return None
    try:
        meta = json.loads(header.decode("utf-8"))
    except (ValueError, UnicodeDecodeError):
        return None
    if not isinstance(meta, dict):
        return None
    tensors = []
    for name, info in meta.items():
        if name == "__metadata__":
            continue
        if not isinstance(info, dict) or "dtype" not in info or "data_offsets" not in info:
            return None
        start, end = info["data_offsets"]
        tensors.append((info["dtype"], start, end))
    return 8 + header_size, tensors


def plan_safetensors(orig_size, data_offset, tensors):
    ordered = sorted(tensors, key=lambda item: item[1])
    plan = []
    if data_offset > 0:
        plan.append((T_IDENTITY, data_offset))
    position = data_offset
    for dtype, start, end in ordered:
        abs_start = data_offset + start
        abs_end = data_offset + end
        if abs_start < position:
            raise ValueError("overlapping safetensors tensor data")
        if abs_start > position:
            plan.append((T_IDENTITY, abs_start - position))
        length = abs_end - abs_start
        width = SAFETENSORS_DTYPE.get(dtype)
        if width is not None and length % width == 0:
            plan.append((PLANE_FOR_WIDTH[width], length))
        else:
            plan.append((T_IDENTITY, length))
        position = abs_end
    if position < orig_size:
        plan.append((T_IDENTITY, orig_size - position))
    total = sum(nbytes for _transform, nbytes in plan)
    if total != orig_size:
        raise ValueError("internal error: segment plan covers %d of %d bytes" % (total, orig_size))
    return plan


def _plane_split(data, width):
    a = np.frombuffer(data, dtype=np.uint8).reshape(-1, width)
    return b"".join(a[:, j].tobytes() for j in range(width))


def _nib_split(data, nb, cols):
    a = np.frombuffer(data, dtype=np.uint8).reshape(nb, cols)
    even = a[:, 0::2]
    odd = a[:, 1::2]
    lo = ((even & 0x0F) | ((odd & 0x0F) << 4)).astype(np.uint8)
    hi = ((even >> 4) | ((odd >> 4) << 4)).astype(np.uint8)
    return lo.tobytes() + hi.tobytes()


def forward_transform(transform, data):
    if transform == T_PLANE2:
        return _plane_split(data, 2)
    if transform == T_PLANE4:
        return _plane_split(data, 4)
    if transform == T_PLANE8:
        return _plane_split(data, 8)

    size = TRANSFORM_BLOCK[transform]
    nb = len(data) // size
    a = np.frombuffer(data, dtype=np.uint8).reshape(nb, size)
    if transform == T_Q4_0:
        return _plane_split(a[:, 0:2].tobytes(), 2) + _nib_split(a[:, 2:18].tobytes(), nb, 16)
    if transform == T_Q4_1:
        return (_plane_split(a[:, 0:2].tobytes(), 2) + _plane_split(a[:, 2:4].tobytes(), 2) +
                _nib_split(a[:, 4:20].tobytes(), nb, 16))
    if transform == T_Q5_0:
        return (_plane_split(a[:, 0:2].tobytes(), 2) + a[:, 2:6].tobytes() +
                _nib_split(a[:, 6:22].tobytes(), nb, 16))
    if transform == T_Q5_1:
        return (_plane_split(a[:, 0:2].tobytes(), 2) + _plane_split(a[:, 2:4].tobytes(), 2) +
                a[:, 4:8].tobytes() + _nib_split(a[:, 8:24].tobytes(), nb, 16))
    if transform == T_Q8_0:
        return _plane_split(a[:, 0:2].tobytes(), 2) + a[:, 2:34].tobytes()
    if transform == T_Q8_1:
        return (_plane_split(a[:, 0:2].tobytes(), 2) + _plane_split(a[:, 2:4].tobytes(), 2) +
                a[:, 4:36].tobytes())
    if transform == T_Q4_K:
        return (_plane_split(a[:, 0:2].tobytes(), 2) + _plane_split(a[:, 2:4].tobytes(), 2) +
                a[:, 4:16].tobytes() + _nib_split(a[:, 16:144].tobytes(), nb, 128))
    if transform == T_Q6_K:
        return (_nib_split(a[:, 0:128].tobytes(), nb, 128) + a[:, 128:192].tobytes() +
                a[:, 192:208].tobytes() + _plane_split(a[:, 208:210].tobytes(), 2))
    raise ValueError("unknown transform %d" % transform)


def expected_bytes(tt, dims):
    """Return (block_bytes, transform) or None when the type is not split."""
    info = TYPE_INFO.get(tt)
    if info is None:
        return None
    block, type_size, transform = info
    elements = 1
    for d in dims:
        elements *= d
    if block != 1 and elements % block != 0:
        return None
    return (elements // block) * type_size, transform


def plan_segments(orig_size, data_offset, tensors):
    """Build the ordered (transform, nbytes) plan covering the whole file."""
    ordered = sorted(tensors, key=lambda item: item[2])
    plan = []
    if data_offset > 0:
        plan.append((T_IDENTITY, data_offset))
    position = data_offset
    for index, (_name, tt, off, dims) in enumerate(ordered):
        start = data_offset + off
        if index + 1 < len(ordered):
            end = data_offset + ordered[index + 1][2]
        else:
            end = orig_size
        if start < position:
            raise ValueError("overlapping tensor data in GGUF tensor table")
        if start > position:
            plan.append((T_IDENTITY, start - position))
        delta = end - start
        info = expected_bytes(tt, dims)
        if info is not None and info[0] <= delta:
            block_bytes, transform = info
            plan.append((transform, block_bytes))
            if delta > block_bytes:
                plan.append((T_IDENTITY, delta - block_bytes))
        else:
            plan.append((T_IDENTITY, delta))
        position = start + delta
    if position < orig_size:
        plan.append((T_IDENTITY, orig_size - position))
    total = sum(nbytes for _transform, nbytes in plan)
    if total != orig_size:
        raise ValueError("internal error: segment plan covers %d of %d bytes" % (total, orig_size))
    return plan


def pack(src, dst, level=9):
    orig_size = os.path.getsize(src)
    with open(src, "rb") as f:
        head = f.read(8)
        f.seek(0)
        if head[:4] == b"GGUF":
            data_offset, tensors = parse_gguf(f)
            header_segments = plan_segments(orig_size, data_offset, tensors)
        else:
            safetensors = parse_safetensors(f)
            if safetensors is not None:
                data_offset, tensors = safetensors
                header_segments = plan_safetensors(orig_size, data_offset, tensors)
            else:
                header_segments = [(T_IDENTITY, orig_size)]
    count = len(header_segments)

    compressor = zlib.compressobj(level, zlib.DEFLATED, 15)
    with open(src, "rb") as f, open(dst, "wb") as out:
        out.write(MAGIC)
        out.write(struct.pack("<II", VERSION, 0))
        out.write(struct.pack("<Q", orig_size))
        out.write(struct.pack("<I", count))
        out.write(struct.pack("<I", 0))
        for transform, nbytes in header_segments:
            out.write(struct.pack("<IIQ", transform, 0, nbytes))

        read = 0
        for transform, nbytes in header_segments:
            data = f.read(nbytes)
            if len(data) != nbytes:
                raise IOError("unexpected EOF at offset %d" % read)
            stream = data if transform == T_IDENTITY else forward_transform(transform, data)
            out.write(compressor.compress(stream))
            read += nbytes
        out.write(compressor.flush())
    return orig_size


def default_output(src):
    """A.gguf -> A.gguf.lumina (keeps the original file intact)."""
    return src + ".lumina"


def main():
    argv = sys.argv[1:]
    if not argv or len(argv) > 3:
        print("usage: %s <input> [output.lumina] [level]" % sys.argv[0])
        print("       default output: <input>.lumina")
        return 1
    src = argv[0]
    dst = argv[1] if len(argv) >= 2 else default_output(src)
    level = int(argv[2]) if len(argv) >= 3 else 9
    original = pack(src, dst, level)
    packed = os.path.getsize(dst)
    print("packed %s" % src)
    print("  original : %d bytes (%.2f GiB)" % (original, original / 1024 ** 3))
    print("  packed   : %d bytes (%.2f GiB)" % (packed, packed / 1024 ** 3))
    print("  ratio    : %.2f%%  (saved %.1f MiB)" % (packed / original * 100.0, (original - packed) / 1024 ** 2))
    print("  output   : %s" % dst)
    print("  original left untouched; load either file directly.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
