#!/usr/bin/env python3
"""Pnickies 32X M3 mkrom. Cart layout (4MB, no SSF):
  0x000000 MD header+boot (md.bin <0x6000)
  0x006000 Z80 player image 8KB
  0x008000 SH-2 lo program (sh2.bin -> SDRAM 0x06001000)
  0x020000 BGM spread streams blob (Z80 bank window)
  0x080000 arcade prg.bin 256KB
  0x0C0000 gfx_packed4.bin 2MB (full pack, no selective packing)
  0x2C0000 translated code (.rom, cart execution, ~380KB)
  0x320000 OKI pack 176156B
Private research only, do not distribute (contains game-derived data).
usage: mkrom.py BUILD_DIR OUT_32X"""
import hashlib, struct, sys, os
B, OUT = sys.argv[1:3]
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PN = os.path.dirname(os.path.dirname(HERE))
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
prg = open(f'{PN}/work/prg.bin','rb').read()
gfx = open(f'{PN}/work/gfx_packed4.bin','rb').read()
oki = open(f'{HERE}/oki_pack.bin','rb').read()
assert len(prg) == 0x40000 and len(gfx) == 0x200000 and len(z80) == 0x2000
put(0x000000, md, 0x6000, 'md.bin')
put(0x006000, z80, 0x2000, 'z80 player')
put(0x008000, sh2, 0x18000, 'sh2.bin (lo)')
put(0x020000, bgm, 0x60000, 'bgm streams')
put(0x080000, prg, 0x40000, 'prg.bin')
put(0x0C0000, gfx, 0x200000, 'gfx_packed4.bin')
put(0x2C0000, rom, 0x60000, 'rom.bin (translated)')
put(0x320000, oki, 0xE0000, 'oki pack')
struct.pack_into('>I', cart, 0x1A4, CART - 1)
ck = 0
for i in range(0x200, CART, 2):
    ck = (ck + struct.unpack_from('>H', cart, i)[0]) & 0xFFFF
struct.pack_into('>H', cart, 0x18E, ck)
open(OUT, 'wb').write(cart)
print(f"cart {len(cart)} B checksum 0x{ck:04X} sha1 {hashlib.sha1(cart).hexdigest()}")
print(f"wrote {OUT} (private research only, do not distribute)")
