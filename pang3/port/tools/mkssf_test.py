#!/usr/bin/env python3
"""Generate build/ssf_test.h: distinctive sample u32s per gfx bank."""
import os, struct
HERE = os.path.dirname(os.path.abspath(__file__))
P3 = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
gfx = open(f'{P3}/work/gfx_packed4.bin', 'rb').read()
def word(b, o): return struct.unpack_from('>I', gfx, b * 0x80000 + o)[0]
rows = []
for b in range(8):
    picks = []
    o = 0
    while len(picks) < 4 and o < 0x7FFF0:
        w = word(b, o)
        if w != 0xFFFFFFFF and all(word(b2, o) != w for b2 in range(8) if b2 != b):
            if all(abs(o - p) > 0x8000 for p, _ in picks):
                picks.append((o, w))
        o += 0x40
    assert len(picks) == 4, (b, picks)
    rows.append(picks)
os.makedirs(f'{os.path.dirname(HERE)}/build', exist_ok=True)
with open(f'{os.path.dirname(HERE)}/build/ssf_test.h', 'w') as f:
    f.write("static const u32 ssf_test_off[8][4] = {\n")
    for r in rows:
        f.write("{" + ",".join("0x%x" % o for o, _ in r) + "},\n")
    f.write("};\nstatic const u32 ssf_test_word[8][4] = {\n")
    for r in rows:
        f.write("{" + ",".join("0x%08Xu" % w for _, w in r) + "},\n")
    f.write("};\n")
print("ssf_test distinctive ok")
