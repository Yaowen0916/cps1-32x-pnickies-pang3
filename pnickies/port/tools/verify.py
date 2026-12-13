#!/usr/bin/env python3
"""Pnickies 32X M3 ROM verify: regions byte-identical to sources,
header/checksum, SH-2 module block. Private research only."""
import hashlib, struct, sys, os
OUT = sys.argv[1]
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PN = os.path.dirname(os.path.dirname(HERE))
cart = open(OUT, 'rb').read()
fails = []
def chk(name, cond):
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)
chk('size 4MB', len(cart) == 0x400000)
chk('header SEGA 32X', cart[0x100:0x108] == b'SEGA 32X')
ck = 0
for i in range(0x200, len(cart), 2):
    ck = (ck + struct.unpack_from('>H', cart, i)[0]) & 0xFFFF
chk('checksum', struct.unpack_from('>H', cart, 0x18E)[0] == ck)
chk('rom end', struct.unpack_from('>I', cart, 0x1A4)[0] == 0x3FFFFF)
def region(name, off, path):
    data = open(path, 'rb').read()
    chk(f'{name} @{off:#x} {len(data)}B', cart[off:off+len(data)] == data)
region('z80 player', 0x6000, f'{HERE}/sndpack/z80_player.bin')
region('bgm streams', 0x20000, f'{HERE}/sndpack/bgm_streams.bin')
region('prg', 0x80000, f'{PN}/work/prg.bin')
region('gfx packed4', 0xC0000, f'{PN}/work/gfx_packed4.bin')
region('oki pack', 0x320000, f'{HERE}/oki_pack.bin')
# SH-2 module block at 0x3C0
name = cart[0x3C0:0x3D0]
ofs, dst, size, mstart, sstart, mvbr, svbr = struct.unpack_from('>7I', cart, 0x3D4)
print(f'module {name} ofs={ofs:#x} dst={dst:#x} size={size:#x} '
      f'mstart={mstart:#x} sstart={sstart:#x} mvbr={mvbr:#x} svbr={svbr:#x}')
chk('sh2 ofs 0x8000', ofs == 0x8000)
chk('sh2 dst 0x1000', dst == 0x1000)
chk('sh2 size fits lo', 0 < size <= 0x7000)
chk('sh2 in cart', cart[ofs:ofs+size] == open(f'{HERE}/build/sh2.bin','rb').read()[:size])
print('sha1', hashlib.sha1(cart).hexdigest())
print('VERIFY', 'FAIL ' + ','.join(fails) if fails else 'ALL PASS')
sys.exit(1 if fails else 0)
