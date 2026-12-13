#!/usr/bin/env python3
"""Pang!3 M3: pack Z80 player (timer halved, fade/tempo) + BGM index.
BGM blob = work/snd/bgm_streams.bin (spread, 263802B, 17 songs,
tick 2.0025ms) at cart 0x10000 (SSF slot0 fixed; Z80 32KB bank window
into MD space). Song index from work/snd/spread_manifest.json.
Private research only."""
import hashlib, json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
P3 = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
KOTR = os.path.join(os.path.dirname(P3), 'kotr-32x')
sys.path.insert(0, os.path.join(KOTR, 'work', 'm8snd'))
sys.path.insert(0, os.path.expanduser('~/workspace/tools/pylibs'))
import m8_build, z80

SND_BASE = 0x10000
def bank_ptr(a): return a >> 15, 0x8000 | (a & 0x7FFF)

def main():
    blob = open(f'{P3}/work/snd/bgm_streams.bin', 'rb').read()
    man = json.load(open(f'{P3}/work/snd/spread_manifest.json'))
    assert len(blob) == man['blob'] == 263802
    assert hashlib.sha1(blob).hexdigest() == man['blob_sha1']
    index = {}
    for row in man['rows']:
        cmd = int(row['cmd'], 16)
        start = SND_BASE + row['blob_offset']
        sbank, sptr = bank_ptr(start)
        if row['loop_offset'] is None:
            lbank, lptr, flags = sbank, sptr, 0
        else:
            lbank, lptr = bank_ptr(start + row['loop_offset'])
            flags = 1
        index[cmd] = [sbank, sptr & 0xFF, sptr >> 8,
                      lbank, lptr & 0xFF, lptr >> 8, flags, 0]
        print(f"cmd{cmd:02x} cart={start:#x} bank={sbank} loop={row['loop_offset']}")
    for cmd in range(0x16):
        if cmd not in index:
            index[cmd] = [0, 0, 0x80, 0, 0, 0x80, 0x80, 0]
    code = z80.Asm().assemble(z80.SourceFile(
        os.path.join(HERE, 'pang3_z80_player.asm')))
    code.resolve()
    img = bytearray(0x2000); code_end = 0
    for addr, data in sorted(code.encode()):
        img[addr:addr + len(data)] = data
        code_end = max(code_end, addr + len(data))
    assert code_end <= 0xD00, hex(code_end)
    for c in range(0x20, 0xCC):
        reg, port = m8_build.code_reg_port(c)
        img[0x0D00 + c] = reg; img[0x0E00 + c] = port
    for cmd, e in index.items():
        img[0x1100 + cmd * 8:0x1100 + cmd * 8 + 8] = bytes(e)
    assert SND_BASE + len(blob) <= 0x80000
    open(os.path.join(HERE, 'z80_player.bin'), 'wb').write(bytes(img))
    open(os.path.join(HERE, 'bgm_streams.bin'), 'wb').write(blob)
    json.dump(dict(snd_base=SND_BASE, songs=len(man['rows']),
                   blob=len(blob), blob_sha1=hashlib.sha1(blob).hexdigest(),
                   player_code_end=code_end),
              open(os.path.join(HERE, 'pack_manifest.json'), 'w'), indent=1)
    print(f"blob {len(blob)} B @{SND_BASE:#x}..{SND_BASE+len(blob):#x} "
          f"code_end {code_end:#x}\nPACK_OK")

if __name__ == '__main__':
    main()
