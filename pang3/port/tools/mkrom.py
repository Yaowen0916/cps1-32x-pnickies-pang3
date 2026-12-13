#!/usr/bin/env python3
"""Pang!3 32X M4 mkrom. Plain 4MB cart, no SSF mapper:
  slots 0-4 fixed identity: md boot / Z80 player 0x6000 / SH-2 lo
  0x8000 / BGM blob 0x10000 / prg 1MB 0x58000 / translated rom
  0x158000 / OKI pack 0x220000 (ends <0x280000)
  gfx_packed4 4MB LZ-compressed (2KB chunks) at file 0x280000
Private research only, do not distribute (contains game-derived data).
usage: mkrom.py BUILD_DIR OUT_32X"""
import hashlib, struct, sys, os
B, OUT = sys.argv[1:3]
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
P3 = os.path.dirname(os.path.dirname(HERE))
CART = 0x400000
cart = bytearray(b'\xff' * CART)
def put(off, data, lim, what):
    assert len(data) <= lim, f"{what} too big {len(data):#x}>{lim:#x}"
    assert cart[off:off+len(data)] == b'\xff' * len(data), f"{what} overlaps @{off:#x}"
    cart[off:off+len(data)] = data
    print(f"  0x{off:06X}  {what:28s} {len(data):8d} B (ends 0x{off+len(data):06X})")
md = open(f'{B}/md.bin','rb').read()
sh2 = open(f'{B}/sh2.bin','rb').read()
rom = open(f'{B}/rom.bin','rb').read()
z80 = open(f'{HERE}/sndpack/z80_player.bin','rb').read()
bgm = open(f'{HERE}/sndpack/bgm_streams.bin','rb').read()
prg = open(f'{P3}/work/prg.bin','rb').read()
gfx = open(f'{P3}/work/gfx_lz.bin','rb').read()
oki = open(f'{P3}/work/snd/oki_pack.bin','rb').read()
assert len(prg) == 0x100000 and len(gfx) <= 0x180000 and len(z80) == 0x2000
assert len(bgm) == 263802 and len(oki) == 306014
put(0x000000, md, 0x6000, 'md.bin')
put(0x006000, z80, 0x2000, 'z80 player')
put(0x008000, sh2, 0x8000, 'sh2.bin (lo)')
put(0x010000, bgm, 0x48000, 'bgm streams')
put(0x058000, prg, 0x100000, 'prg.bin')
put(0x158000, rom, 0xCA000, 'rom.bin (translated)')
put(0x220000, oki, 0x60000, 'oki pack')
put(0x280000, gfx, 0x180000, 'gfx_lz.bin (M4, no SSF)')
struct.pack_into('>I', cart, 0x1A4, CART - 1)
ck = 0
for i in range(0x200, CART, 2):
    ck = (ck + struct.unpack_from('>H', cart, i)[0]) & 0xFFFF
struct.pack_into('>H', cart, 0x18E, ck)
open(OUT, 'wb').write(cart)
print(f"cart {len(cart)} B checksum 0x{ck:04X} sha1 {hashlib.sha1(cart).hexdigest()}")
print(f"wrote {OUT} (private research only, do not distribute)")
