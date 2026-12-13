#!/usr/bin/env python3
"""Pnickies (pnickj) CPS-1 gfx full pack for 32X -- private research only.

Reads the reference extracted ROM files in ../work/pnij_* (from your
pnickj.zip, SHA-1 6942354c3a8fc95f7dab3ee447fa379c65c5aabc), verifies each
gfx file's SHA-1 against MAME 0.264 `-listxml pnickj`, and assembles the
complete 2 MB CPS-1 gfx region with NO selective packing / NO compression:

  work/gfx.bin          raw gfx region, byte-identical to MAME `:gfx`
                        (verified separately by region dump hash, see
                        GFX_PACK.md). 16 x 128 KB files, ROM_SKIP(7)
                        byte interleave: 8 files per 1 MB half,
                        gfx[base + i*8 + slot] = file[slot][i].
  work/gfx_packed4.bin  same size / same tile & group order, pre-decoded
                        to 4bpp packed pens (2 pixels/byte, high nibble =
                        left pixel) for fast SH-2 blitting. Lossless:
                        re-encoding it to planar reproduces gfx.bin
                        exactly (checked in this script).

Only ONE of the two goes into the 4 MB cart ROM. Do not distribute
either file; they contain game assets. This script is the
reproducible part.

Tile format (CPS-1, same decode as KotR work/m6gfx/cpsgfx.py:pens):
  raw: sequence of 4-byte groups; one group = 8 horizontal pixels.
       byte k (0..3) is bitplane k; pixel j (0 = leftmost) pen bit k =
       (byte_k >> (7-j)) & 1. Pen 15 = transparent.
  16x16 tile = 128 B = 32 groups: row r = groups 2r (px 0-7), 2r+1 (px 8-15)
  32x32 tile = 512 B = 128 groups: row r = groups 4r..4r+3 left to right
  packed4 keeps identical offsets: 16x16 code c at c*128, row r at +r*8,
  left half +0 / right half +4, each byte = (pen_left<<4)|pen_right.
"""
import hashlib
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(HERE, "..", "work")

# MAME 0.264 -listxml pnickj, region "gfx": (filename, offset, sha1).
# offset = base + slot; ROM_SKIP(7) byte interleave within each 1 MB half.
GFX_FILES = [
    ("pnij_09.4b", 0x000000, "eba5de6cd9bb0c4ad76a13bddc9cdeb2e4380122"),
    ("pnij_01.4a", 0x000001, "9bcd8716f90ccd410543ffcdc5c2916077b8d4c3"),
    ("pnij_13.9b", 0x000002, "5a7a7fecba7de8b8cf4a284b2ae7adae901623f6"),
    ("pnij_05.9a", 0x000003, "aa1e13cf9e7cf0458bb5c4332b1ea73034f9a874"),
    ("pnij_26.5e", 0x000004, "3c2b28b4a4d457aa94a760dfca0181a9f050c319"),
    ("pnij_18.5c", 0x000005, "7c89aca230f176e12f995892f9d1bce22c57fbdf"),
    ("pnij_38.8h", 0x000006, "2129460e06eb64019fc5f7eab6334ff43229b995"),
    ("pnij_32.8f", 0x000007, "9e94ae434b50ecf82781080e11d0c4741e992d0d"),
    ("pnij_10.5b", 0x100000, "7c86db3f2acca1252d403c5f12c871d0357fa109"),
    ("pnij_02.5a", 0x100001, "c4a29d45c4257c8871038d3c9b13140e874db0c1"),
    ("pnij_14.10b", 0x100002, "a273b8b8fbfd5d31d25479a9ede09ce35e1cc873"),
    ("pnij_06.10a", 0x100003, "bc17cc1c8535e3d202588893713926b6c06f92fd"),
    ("pnij_27.7e", 0x100004, "44c93fa5eedcafc8dc6d88ee827c6cadc9c671f0"),
    ("pnij_19.7c", 0x100005, "a3b5b3013012efa1860699648518f8d8031c5f30"),
    ("pnij_39.9h", 0x100006, "b5b7ed5588ecd884b20dd50bfc5385a9af03c5d8"),
    ("pnij_33.9f", 0x100007, "0afe84d8d89f8d45afc79f6172337e622e29a8a2"),
]
GFX_SIZE = 0x200000  # 2 MB


def sha1(b):
    return hashlib.sha1(b).hexdigest()


def assemble(order=GFX_FILES):
    g = np.zeros(GFX_SIZE, np.uint8)
    for name, offset, want in order:
        path = os.path.join(WORK, name)
        data = open(path, "rb").read()
        assert len(data) == 0x20000, (name, len(data))
        got = sha1(data)
        assert got == want, f"{name} sha1 {got} != MAME {want}"
        base, slot = offset & ~7, offset & 7
        g[base + slot:base + 0x100000:8] = np.frombuffer(data, np.uint8)
    return g.tobytes()


def pens(gfx):
    """Raw gfx -> pen array (groups, 8), KotR cpsgfx.pens formula."""
    a = np.frombuffer(gfx, np.uint8).reshape(-1, 4)
    bits = np.unpackbits(a, axis=1).reshape(-1, 4, 8)
    return ((bits[:, 3] << 3) | (bits[:, 2] << 2)
            | (bits[:, 1] << 1) | bits[:, 0]).astype(np.uint8)


def to_packed4(gfx):
    p = pens(gfx)                                   # (groups, 8)
    return ((p[:, 0::2] << 4) | p[:, 1::2]).astype(np.uint8).tobytes()


def packed4_to_planar(packed):
    a = np.frombuffer(packed, np.uint8).reshape(-1, 4)
    p = np.empty((len(a), 8), np.uint8)
    p[:, 0::2] = a >> 4
    p[:, 1::2] = a & 15
    out = np.zeros((len(a), 4), np.uint8)
    for k in range(4):
        out[:, k] = np.packbits((p >> k) & 1, axis=1)[:, 0]
    return out.tobytes()


def coherence(gfx):
    """Neighbour-pen equality on non-blank 16x16 tiles (KotR M5 metric)."""
    t = pens(gfx).reshape(-1, 16, 16)
    blank = (t == 15).all(axis=(1, 2))
    nb = t[~blank]
    return {
        "tiles16": int(len(t)),
        "blank16": int(blank.sum()),
        "blank16_frac": round(float(blank.mean()), 4),
        "heq": round(float((nb[:, :, :-1] == nb[:, :, 1:]).mean()), 4),
        "veq": round(float((nb[:, :-1, :] == nb[:, 1:, :]).mean()), 4),
    }


def main():
    gfx = assemble()
    packed = to_packed4(gfx)
    assert len(gfx) == len(packed) == GFX_SIZE
    # Lossless proof: packed4 -> planar must reproduce gfx.bin exactly.
    assert packed4_to_planar(packed) == gfx, "packed4 round-trip mismatch"

    # Sanity contrast: naive numeric file order must score worse.
    naive = sorted(GFX_FILES, key=lambda e: e[0])
    naive_order = [(n, (i // 8) * 0x100000 + (i % 8), s)
                   for i, (n, _, s) in enumerate(naive)]
    # assemble() asserts sha1 per file, fine; offsets reassigned naive.
    gfx_naive = assemble(naive_order)

    t16 = np.frombuffer(gfx, np.uint8).reshape(-1, 128)
    uniq16 = len(np.unique(t16, axis=0))
    t32 = np.frombuffer(gfx, np.uint8).reshape(-1, 512)
    blank32 = int((pens(gfx).reshape(-1, 32, 32) == 15).all(axis=(1, 2)).sum())
    pen_hist = np.bincount(pens(gfx).ravel(), minlength=16)

    stats = {
        "gfx_bin_bytes": len(gfx),
        "gfx_bin_sha1": sha1(gfx),
        "gfx_packed4_bytes": len(packed),
        "gfx_packed4_sha1": sha1(packed),
        "packed4_roundtrip": "byte-identical to gfx.bin",
        "input_files_sha1_vs_mame_listxml": "16/16 match",
        "mame_order": coherence(gfx),
        "naive_numeric_order": coherence(gfx_naive),
        "unique_tiles16": int(uniq16),
        "tiles32": int(len(t32)),
        "blank32": blank32,
        "ff_bytes": int((np.frombuffer(gfx, np.uint8) == 0xFF).sum()),
        "00_bytes": int((np.frombuffer(gfx, np.uint8) == 0x00).sum()),
        "pen15_frac": round(float(pen_hist[15] / pen_hist.sum()), 4),
        "pen_hist": [int(x) for x in pen_hist],
        "half0_sha1": sha1(gfx[:0x100000]),
        "half1_sha1": sha1(gfx[0x100000:]),
    }
    with open(os.path.join(WORK, "gfx.bin"), "wb") as f:
        f.write(gfx)
    with open(os.path.join(WORK, "gfx_packed4.bin"), "wb") as f:
        f.write(packed)
    with open(os.path.join(WORK, "gfx_pack_stats.json"), "w") as f:
        json.dump(stats, f, indent=1)
    print(json.dumps(stats, indent=1))


if __name__ == "__main__":
    sys.exit(main())
