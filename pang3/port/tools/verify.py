#!/usr/bin/env python3
"""Pang!3 32X M4 ROM verify: regions byte-identical to sources,
header/checksum, SH-2 module block. Private research only."""
import hashlib, struct, sys, os
OUT = sys.argv[1]
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
P3 = os.path.dirname(os.path.dirname(HERE))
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
region('bgm streams', 0x10000, f'{HERE}/sndpack/bgm_streams.bin')
region('prg', 0x58000, f'{P3}/work/prg.bin')
region('gfx lz', 0x280000, f'{P3}/work/gfx_lz.bin')
region('oki pack', 0x220000, f'{P3}/work/snd/oki_pack.bin')
name = cart[0x3C0:0x3D0]
ofs, dst, size, mstart, sstart, mvbr, svbr = struct.unpack_from('>7I', cart, 0x3D4)
print(f'module {name} ofs={ofs:#x} dst={dst:#x} size={size:#x} '
      f'mstart={mstart:#x} sstart={sstart:#x} mvbr={mvbr:#x} svbr={svbr:#x}')
chk('sh2 ofs 0x8000', ofs == 0x8000)
chk('sh2 dst 0x1000', dst == 0x1000)
chk('sh2 size fits lo', 0 < size <= 0x7000)
chk('sh2 in cart', cart[ofs:ofs+size] == open(f'{HERE}/build/sh2.bin','rb').read()[:size])
chk('rom in cart', cart[0x158000:0x158000+os.path.getsize(f'{HERE}/build/rom.bin')] ==
    open(f'{HERE}/build/rom.bin','rb').read())
print('sha1', hashlib.sha1(cart).hexdigest())
print('VERIFY', 'FAIL ' + ','.join(fails) if fails else 'ALL PASS')
sys.exit(1 if fails else 0)
