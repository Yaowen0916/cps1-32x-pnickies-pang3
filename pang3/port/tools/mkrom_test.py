#!/usr/bin/env python3
"""4MB MAME-test variant: MAME 0.264 segfaults loading >4MB 32X carts
(verified with pnickj ROM padded to 8MB). Same fixed region; gfx
banks 3,4,5 placed at file banks 5,6,7 (slave compiled SSF_TEST4M
maps them); other gfx banks alias bank3 (wrong tiles expected for
s3 background bank6/7). For pipeline verification only, NOT the
deliverable. Private research only."""
import hashlib, struct, sys
B, OUT = sys.argv[1:3]
cart = bytearray(b'\xff' * 0x400000)
def put(off, data, what):
    cart[off:off+len(data)] = data
    print(f"  0x{off:06X} {what} {len(data)} B")
import os
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
P3 = os.path.dirname(os.path.dirname(HERE))
put(0x000000, open(f'{B}/md.bin','rb').read(), 'md')
put(0x006000, open(f'{HERE}/sndpack/z80_player.bin','rb').read(), 'z80')
put(0x008000, open(f'{B}/sh2.bin','rb').read(), 'sh2')
put(0x010000, open(f'{HERE}/sndpack/bgm_streams.bin','rb').read(), 'bgm')
put(0x058000, open(f'{P3}/work/prg.bin','rb').read(), 'prg')
put(0x158000, open(f'{B}/rom.bin','rb').read(), 'rom')
put(0x220000, open(f'{P3}/work/snd/oki_pack.bin','rb').read(), 'oki')
gfx = open(f'{P3}/work/gfx_packed4.bin','rb').read()
for i, b in enumerate((3, 4, 5)):
    put(0x280000 + i * 0x80000, gfx[b*0x80000:(b+1)*0x80000], f'gfx bank{b}')
struct.pack_into('>I', cart, 0x1A4, 0x3FFFFF)
ck = sum(struct.unpack_from('>H', cart, i)[0] for i in range(0x200, len(cart), 2)) & 0xFFFF
struct.pack_into('>H', cart, 0x18E, ck)
open(OUT, 'wb').write(cart)
print(f"test cart {len(cart)} sha1 {hashlib.sha1(cart).hexdigest()}")
