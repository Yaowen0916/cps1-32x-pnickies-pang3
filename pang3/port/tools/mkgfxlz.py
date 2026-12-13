#!/usr/bin/env python3
"""Pang!3 32X M4: compress gfx_packed4 (4MB) into 2KB-chunk LZ blob
so the whole cart fits 4MB with no SSF mapper (PicoDrive M3 black
screen after title: SSF banks beyond 4MB not reliably visible to
the slave through the 0x02000000 window).

Blob layout at cart 0x280000: index of 2048 u32 BE offsets (relative
to blob start), then chunk streams. Token format:
  c < 128        literal run, c+1 bytes follow
  128 <= c < 192 match len c-128+3, 1-byte offset-1 (offset <= 256)
  c >= 192       match len c-192+3, 2-byte BE offset-1
Decoder: sh2/render.c gfx_tile(). Round-trip verified here.
Private research only, do not distribute."""
import os, struct

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
P3 = os.path.dirname(os.path.dirname(HERE))
CS = 2048

def enc(chunk):
    out = bytearray(); n = len(chunk); i = 0; lit = 0; table = {}
    def flush(end):
        nonlocal lit
        while lit < end:
            m = min(128, end - lit)
            out.append(m - 1); out.extend(chunk[lit:lit + m]); lit += m
    while i < n:
        best = 0; bestoff = 0
        if i + 3 <= n:
            key = chunk[i:i + 3]
            for j in reversed(table.get(key, [])[-16:]):
                l = 0
                while i + l < n and l < 66 and chunk[j + l] == chunk[i + l]:
                    l += 1
                if l >= 3:
                    score = l - (0 if i - j <= 256 else 1)
                    bscore = best - (0 if bestoff <= 256 else 1) if best else -1
                    if score > bscore:
                        best = l; bestoff = i - j
                if best >= 66:
                    break
            table.setdefault(key, []).append(i)
        if best >= 3 and (best >= 4 or bestoff <= 256):
            flush(i)
            if bestoff <= 256:
                out.append(128 + best - 3); out.append(bestoff - 1)
            else:
                out.append(192 + best - 3)
                out.append((bestoff - 1) >> 8); out.append((bestoff - 1) & 255)
            for k in range(i + 1, min(i + best, n - 2)):
                table.setdefault(chunk[k:k + 3], []).append(k)
            i += best; lit = i
        else:
            i += 1
    flush(n)
    return bytes(out)

def dec(src, n=CS):
    out = bytearray(); i = 0
    while len(out) < n:
        c = src[i]; i += 1
        if c < 128:
            out.extend(src[i:i + c + 1]); i += c + 1
        elif c < 192:
            ln = c - 128 + 3; off = src[i] + 1; i += 1
            for _ in range(ln):
                out.append(out[-off])
        else:
            ln = c - 192 + 3; off = ((src[i] << 8) | src[i + 1]) + 1; i += 2
            for _ in range(ln):
                out.append(out[-off])
    assert len(out) == n
    return bytes(out)

gfx = open(f'{P3}/work/gfx_packed4.bin', 'rb').read()
assert len(gfx) == 0x400000
chunks = [enc(gfx[i:i + CS]) for i in range(0, len(gfx), CS)]
for idx, e in enumerate(chunks):
    assert dec(e) == gfx[idx * CS:(idx + 1) * CS], f'roundtrip chunk {idx}'
blob = bytearray()
off = len(chunks) * 4
for e in chunks:
    blob += struct.pack('>I', off); off += len(e)
for e in chunks:
    blob += e
assert len(blob) <= 0x180000, f'gfx_lz too big {len(blob)}'
open(f'{P3}/work/gfx_lz.bin', 'wb').write(blob)
print(f'gfx_lz {len(blob)} B ({len(chunks)} chunks, roundtrip ok, '
      f'fits cart 0x280000..0x{0x280000 + len(blob):06X})')
