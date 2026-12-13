#!/usr/bin/env python3
"""Pnickies M3: pack Z80 player + spread BGM streams (KotR M10C method).
Bundle work/snd/pnickj_bgm6.bin (P7BG, 47 songs cmd 01-03/20-4B).
Streams at cart 0x20000 (Z80 bank window). Spread exceptions per
analysis/SOUND.md: cmd20 spread-equivalence fails (per-loop variation),
cmd27/29 overflow cap 56 by 5/1 writes/tick -> those three ship
unspread (player wait-debt absorbs bursts). Private research only."""
import hashlib, json, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
PN = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))  # pnickj-32x
KOTR = os.path.join(os.path.dirname(PN), 'kotr-32x')
sys.path.insert(0, os.path.join(KOTR, 'work', 'm8snd'))
sys.path.insert(0, os.path.expanduser('~/workspace/tools/pylibs'))
import m8_spread, m8_build, z80

SND_BASE = 0x20000
BUNDLE = os.path.join(PN, 'work', 'snd', 'pnickj_bgm6.bin')
UNSPREAD = {0x20, 0x27, 0x29}

def sha1(b): return hashlib.sha1(b).hexdigest()
def bank_ptr(a): return a >> 15, 0x8000 | (a & 0x7FFF)

def main():
    bundle = open(BUNDLE, 'rb').read()
    assert bundle[:4] == b'P7BG', bundle[:4]
    ver, count = struct.unpack_from('<HH', bundle, 4)
    assert count == 47, count
    blob = bytearray(); index = {}; rows = []
    for i in range(count):
        cmd, kept, drop, off, ln, loop_off, loop_tick, total, _z1, _z2 = \
            struct.unpack_from('<BBHIIIIIII', bundle, 8 + 32 * i)
        raw = bundle[off:off + ln]
        lt = None if loop_off == 0xFFFFFFFF else loop_tick
        if cmd in UNSPREAD:
            sdata, sloff = raw, (loop_off if lt is not None else 0)
            st = dict(max_load=-1, overflow=-1)
            sok = ook = True
        else:
            ev, tot = m8_spread.parse(raw)
            assert tot == total, (cmd, tot, total)
            nev, ntotal, nlt, st = m8_spread.spread([list(e) for e in ev], tot, lt)
            sdata, sloff = m8_spread.encode(nev, ntotal, nlt)
            sok, ook, ns, no = m8_spread.verify(raw, sdata, lt, nlt)
            assert sok and ook and st['overflow'] == 0 and st['max_load'] <= 56, \
                (hex(cmd), sok, ook, st)
        start = SND_BASE + len(blob)
        sbank, sptr = bank_ptr(start)
        if lt is None:
            lbank, lptr, flags = sbank, sptr, 0
        else:
            lbank, lptr = bank_ptr(start + sloff); flags = 1
        index[cmd] = [sbank, sptr & 0xFF, sptr >> 8,
                      lbank, lptr & 0xFF, lptr >> 8, flags, 0]
        blob += sdata
        rows.append(dict(cmd=f'{cmd:02x}', raw=len(raw), packed=len(sdata),
                         spread=cmd not in UNSPREAD, cart=start,
                         max_load=st['max_load'], sha1=sha1(sdata)))
        print(f"cmd{cmd:02x} {'raw ' if cmd in UNSPREAD else 'spread'} "
              f"{len(sdata)} @{start:#x} maxload={st['max_load']}")
    # invalid entries for non-BGM cmds in index range
    for cmd in range(0x4C):
        if cmd not in index:
            index[cmd] = [0, 0, 0x80, 0, 0, 0x80, 0x80, 0]
    code = z80.Asm().assemble(z80.SourceFile(
        os.path.join(HERE, 'pnickj_z80_player.asm')))
    code.resolve()
    img = bytearray(0x2000); code_end = 0
    for addr, data in sorted(code.encode()):
        img[addr:addr + len(data)] = data
        code_end = max(code_end, addr + len(data))
    assert code_end <= 0xD00, hex(code_end)
    for c in range(256):
        if 0x20 <= c <= 0xCB:
            reg, port = m8_build.code_reg_port(c)
            img[0x0D00 + c] = reg; img[0x0E00 + c] = port
    for cmd, e in index.items():
        img[0x1100 + cmd * 8:0x1100 + cmd * 8 + 8] = bytes(e)
    assert SND_BASE + len(blob) <= 0x80000, hex(SND_BASE + len(blob))
    open(os.path.join(HERE, 'z80_player.bin'), 'wb').write(bytes(img))
    open(os.path.join(HERE, 'bgm_streams.bin'), 'wb').write(bytes(blob))
    json.dump(dict(snd_base=SND_BASE, songs=len(rows), blob=len(blob),
                   blob_sha1=sha1(bytes(blob)), player_code_end=code_end,
                   rows=rows),
              open(os.path.join(HERE, 'pack_manifest.json'), 'w'), indent=1)
    print(f"blob {len(blob)} B @{SND_BASE:#x}..{SND_BASE+len(blob):#x} "
          f"sha1 {sha1(bytes(blob))} code_end {code_end:#x}\nPACK_OK")

if __name__ == '__main__':
    main()
