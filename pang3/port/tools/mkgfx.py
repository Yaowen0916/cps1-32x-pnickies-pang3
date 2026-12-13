#!/usr/bin/env python3
"""Pang!3 gfx.bin (4MB planar) -> gfx_packed4.bin (4MB nibble-packed,
full pack, no compression/selective packing). Conversion is per 128B
block (16x16 tile): raw [y][xgroup][plane] -> packed rows of pens,
hi nibble = even x. Same format as pnickj gfx_packed4 (verified
byte-identical reproduction from pnickj gfx.bin); consistent for
8x8 (code*64, row stride 8), 16x16 (code*128) and 32x32 (code*512,
row stride 16) tile interpretations. Private research only."""
import hashlib, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
P3 = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
raw = np.frombuffer(open(f'{P3}/work/gfx.bin','rb').read(), dtype=np.uint8).astype(int)
assert len(raw) == 0x400000, len(raw)
b = raw.reshape(-1, 16, 2, 4)
pens = np.zeros((b.shape[0], 16, 16), int)
for p in range(4):
    for j in range(8):
        pens[:, :, j] |= ((b[:, :, 0, p] >> (7 - j)) & 1) << p
        pens[:, :, 8 + j] |= ((b[:, :, 1, p] >> (7 - j)) & 1) << p
out = ((pens[:, :, 0::2] << 4) | pens[:, :, 1::2]).astype(np.uint8).tobytes()
open(f'{P3}/work/gfx_packed4.bin', 'wb').write(out)
print(f'gfx_packed4 {len(out)} B sha1 {hashlib.sha1(out).hexdigest()}')
