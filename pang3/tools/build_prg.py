#!/usr/bin/env python3
"""Build decrypted 1MB prg.bin from your own pang3.zip.
MAME cps1.cpp pang3: ROM_LOAD16_WORD_SWAP pa3e_17a.11l @0, pa3e_16a.10l @0x80000;
init_pang3 decrypts low byte of each word in 0x80000-0xFFFFF (C-board-ish
bit shuffle, NOT CPS-2 encryption)."""
import zipfile, os, hashlib, sys
src = os.path.expanduser('pang3.zip (your own copy)')
out = os.path.expanduser('~/workspace/rusty-port/pang3-32x/work/prg.bin')
z = zipfile.ZipFile(src)
def wordswap(d):
    o = bytearray(len(d)); o[0::2]=d[1::2]; o[1::2]=d[0::2]; return o
prg = wordswap(z.read('pa3e_17a.11l')) + wordswap(z.read('pa3e_16a.10l'))
assert len(prg)==0x100000
for a in range(0x80000,0x100000,2):
    s=prg[a+1]; dst=0
    if s&0x01: dst^=0x04
    if s&0x02: dst^=0x21
    if s&0x04: dst^=0x01
    if not s&0x08: dst^=0x50
    if s&0x10: dst^=0x40
    if s&0x20: dst^=0x06
    if s&0x40: dst^=0x08
    if not s&0x80: dst^=0x88
    prg[a+1]=dst
open(out,'wb').write(prg)
print(out,len(prg),'sha1',hashlib.sha1(prg).hexdigest())
for i in range(0,0x80,4):
    print(f'vec {i//4:2d} @{i:02x} {int.from_bytes(prg[i:i+4],"big"):08x}')
