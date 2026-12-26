#!/usr/bin/env python3
# ---------------------------------------------------------------------------
# Lumina lossless model unpacker / verifier (container v3).
#
# Reverses scripts/lumina_pack.py without any ggml dependency: the container
# only carries reversible byte permutations plus a DEFLATE stream, so this
# reference implementation works for GGUF and non-GGUF inputs alike.
#
#   python lumina_unpack.py unpack model.gguf.lumina model.gguf
#   python lumina_unpack.py verify model.gguf.lumina model.gguf
# ---------------------------------------------------------------------------
import hashlib
import os
import struct
import sys
import zlib

import numpy as np

MAGIC = b"LGGC"
VERSION = 3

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

TRANSFORM_BLOCK = {
    T_Q4_0: 18, T_Q4_1: 20, T_Q5_0: 22, T_Q5_1: 24,
    T_Q8_0: 34, T_Q8_1: 36, T_Q4_K: 144, T_Q6_K: 210,
}


def _inv_nibbles(lo, hi):
    """lo/hi are (nb, pairs) uint8; returns the interleaved (nb, 2*pairs) bytes."""
    out = np.empty((lo.shape[0], 2 * lo.shape[1]), dtype=np.uint8)
    out[:, 0::2] = (lo & 0x0F) | ((hi & 0x0F) << 4)
    out[:, 1::2] = (lo >> 4) | ((hi >> 4) << 4)
    return out


def inverse_transform(transform, data):
    n = len(data)
    if transform == T_IDENTITY:
        return data
    if transform in (T_PLANE2, T_PLANE4, T_PLANE8):
        width = {T_PLANE2: 2, T_PLANE4: 4, T_PLANE8: 8}[transform]
        rows = n // width
        return np.frombuffer(data, np.uint8).reshape(width, rows).T.tobytes()

    size = TRANSFORM_BLOCK[transform]
    nb = n // size
    raw = np.frombuffer(data, np.uint8)

    def chunk(offset, count, cols=None):
        view = raw[offset:offset + count]
        return view.reshape(count // cols, cols) if cols else view

    if transform == T_Q4_0:
        d = np.stack([chunk(0, nb), chunk(nb, nb)], axis=1)
        q = _inv_nibbles(chunk(2 * nb, 8 * nb, 8), chunk(10 * nb, 8 * nb, 8))
        return np.concatenate([d, q], axis=1).tobytes()
    if transform == T_Q4_1:
        d = np.stack([chunk(0, nb), chunk(nb, nb)], axis=1)
        m = np.stack([chunk(2 * nb, nb), chunk(3 * nb, nb)], axis=1)
        q = _inv_nibbles(chunk(4 * nb, 8 * nb, 8), chunk(12 * nb, 8 * nb, 8))
        return np.concatenate([d, m, q], axis=1).tobytes()
    if transform == T_Q5_0:
        d = np.stack([chunk(0, nb), chunk(nb, nb)], axis=1)
        qh = chunk(2 * nb, 4 * nb, 4)
        q = _inv_nibbles(chunk(6 * nb, 8 * nb, 8), chunk(14 * nb, 8 * nb, 8))
        return np.concatenate([d, qh, q], axis=1).tobytes()
    if transform == T_Q5_1:
        d = np.stack([chunk(0, nb), chunk(nb, nb)], axis=1)
        m = np.stack([chunk(2 * nb, nb), chunk(3 * nb, nb)], axis=1)
        qh = chunk(4 * nb, 4 * nb, 4)
        q = _inv_nibbles(chunk(8 * nb, 8 * nb, 8), chunk(16 * nb, 8 * nb, 8))
        return np.concatenate([d, m, qh, q], axis=1).tobytes()
    if transform == T_Q8_0:
        d = np.stack([chunk(0, nb), chunk(nb, nb)], axis=1)
        return np.concatenate([d, chunk(2 * nb, 32 * nb, 32)], axis=1).tobytes()
    if transform == T_Q8_1:
        d = np.stack([chunk(0, nb), chunk(nb, nb)], axis=1)
        s = np.stack([chunk(2 * nb, nb), chunk(3 * nb, nb)], axis=1)
        return np.concatenate([d, s, chunk(4 * nb, 32 * nb, 32)], axis=1).tobytes()
    if transform == T_Q4_K:
        d = np.stack([chunk(0, nb), chunk(nb, nb)], axis=1)
        dmin = np.stack([chunk(2 * nb, nb), chunk(3 * nb, nb)], axis=1)
        scales = chunk(4 * nb, 12 * nb, 12)
        q = _inv_nibbles(chunk(16 * nb, 64 * nb, 64), chunk(80 * nb, 64 * nb, 64))
        return np.concatenate([d, dmin, scales, q], axis=1).tobytes()
    if transform == T_Q6_K:
        ql = _inv_nibbles(chunk(0, 64 * nb, 64), chunk(64 * nb, 64 * nb, 64))
        qh = chunk(128 * nb, 64 * nb, 64)
        scales = chunk(192 * nb, 16 * nb, 16)
        d = np.stack([chunk(208 * nb, nb), chunk(209 * nb, nb)], axis=1)
        return np.concatenate([ql, qh, scales, d], axis=1).tobytes()
    raise ValueError("unknown transform %d" % transform)


class Decompressor:
    def __init__(self, source):
        self.source = source
        self.inflater = zlib.decompressobj()
        self.pending = b""
        self.eof = False

    def read(self, n):
        parts = []
        got = 0
        while got < n:
            if self.pending:
                take = self.pending[: n - got]
                self.pending = self.pending[len(take):]
                parts.append(take)
                got += len(take)
                continue
            chunk = self.source.read(1 << 20)
            if not chunk:
                raise EOFError("truncated compressed stream")
            self.pending = self.inflater.decompress(chunk)
        return b"".join(parts)


def parse_header(f):
    if f.read(4) != MAGIC:
        raise ValueError("not a Lumina container")
    version, flags = struct.unpack("<II", f.read(8))
    if version != VERSION:
        raise ValueError("unsupported container version %d" % version)
    orig_size = struct.unpack("<Q", f.read(8))[0]
    n_segments, _reserved = struct.unpack("<II", f.read(8))
    segments = []
    for _ in range(n_segments):
        transform, _pad, nbytes = struct.unpack("<IIQ", f.read(16))
        segments.append((transform, nbytes))
    if sum(n for _t, n in segments) != orig_size:
        raise ValueError("segment sizes do not add up to the original size")
    return orig_size, segments


def unpack(src, dst):
    with open(src, "rb") as f:
        orig_size, segments = parse_header(f)
        decompressor = Decompressor(f)
        written = 0
        with open(dst, "wb") as out:
            for transform, nbytes in segments:
                if nbytes == 0:
                    continue
                data = decompressor.read(nbytes)
                out.write(inverse_transform(transform, data))
                written += nbytes
    if written != orig_size:
        raise ValueError("wrote %d of %d bytes" % (written, orig_size))
    return orig_size


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main():
    argv = sys.argv[1:]
    if len(argv) != 3 or argv[0] not in ("unpack", "verify"):
        print("usage: %s unpack <input.lumina> <output>" % sys.argv[0])
        print("       %s verify <input.lumina> <original>" % sys.argv[0])
        return 1
    mode, src, dst = argv
    if mode == "unpack":
        unpack(src, dst)
        print("unpacked %s -> %s" % (src, dst))
        return 0
    tmp = dst + ".lumina-verify"
    unpack(src, tmp)
    ok = sha256(tmp) == sha256(dst) and os.path.getsize(tmp) == os.path.getsize(dst)
    os.remove(tmp)
    if ok:
        print("OK: %s matches %s" % (src, dst))
        return 0
    print("MISMATCH: %s does not match %s" % (src, dst))
    return 2


if __name__ == "__main__":
    sys.exit(main())
