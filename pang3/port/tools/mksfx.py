#!/usr/bin/env python3
"""work/snd/sfx_tab.csv -> sh2/sfx_tab.h (78 cmds, 95 events incl.
multi-trigger sequences with delay_ms and stop masks)."""
import csv, os, collections
HERE = os.path.dirname(os.path.abspath(__file__))
P3 = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
rows = list(csv.DictReader(open(f'{P3}/work/snd/sfx_tab.csv')))
by = collections.defaultdict(list)
for r in rows:
    cmd = int(r['cmd'], 16)
    delay_f = round(int(r['delay_ms']) * 60 / 1000)
    if r['kind'] == 'oki_stop':
        by[cmd].append((0x80, int(r['chanvol'], 16), delay_f))
    else:
        by[cmd].append((int(r['phrase']), int(r['chanvol'], 16), delay_f))
pool = []; idx = {}
for cmd in sorted(by):
    idx[cmd] = (len(pool), len(by[cmd])); pool += by[cmd]
out = ["/* Pang!3 SFX cmd -> OKI events (work/snd/sfx_tab.csv, sndref scan).",
       " * phrase 0x80 = stop, chanvol = stop mask bits3-6; delay in frames. */",
       "static const struct { u8 phrase, chanvol; u16 delay_f; } sfx_pool[] = {"]
for i in range(0, len(pool), 4):
    out.append("  " + "".join("{%d,0x%02x,%d}," % e for e in pool[i:i+4]))
out.append("};")
out.append("static const struct { u8 off, n; } sfx_tab[256] = {")
for base in range(0, 256, 8):
    cells = []
    for cmd in range(base, base + 8):
        o, n = idx.get(cmd, (0, 0)); cells.append("{%d,%d}" % (o, n))
    out.append("  " + ",".join(cells) + ",")
out.append("};")
open(f'{os.path.dirname(HERE)}/sh2/sfx_tab.h', 'w').write("\n".join(out) + "\n")
print(f"sfx cmds {len(by)} events {len(pool)}")
