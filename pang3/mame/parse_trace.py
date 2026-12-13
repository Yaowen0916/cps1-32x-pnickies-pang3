#!/usr/bin/env python3
"""Parse MAME debugger trace (file or FIFO) -> exec_pcs/hot/disp/stats.
Adapted from kotr-32x/mame/parse_trace.py. Usage: parse_trace.py <trace> <out_prefix>
"""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import m68k

def main():
    trace_path, prefix = sys.argv[1], sys.argv[2]
    base = os.path.dirname(os.path.abspath(__file__))
    prg = open(os.path.join(base, '..', 'work', 'prg.bin'), 'rb').read()
    img = m68k.Image(prg); prg_len = len(prg)
    length_cache = {}; counts = {}; jump_entries = {}; non_rom = {}
    total = 0; prev_pc = None; prev_len = None
    with open(trace_path, 'rb') as f:
        for raw in f:
            try: pc = int(raw.split(b':', 1)[0], 16)
            except ValueError: continue
            total += 1
            counts[pc] = counts.get(pc, 0) + 1
            if prev_pc is not None and prev_len is not None:
                if pc != (prev_pc + prev_len) & 0xFFFFFF:
                    jump_entries[pc] = jump_entries.get(pc, 0) + 1
            n = length_cache.get(pc)
            if n is None:
                if 0 <= pc < prg_len:
                    try: n, _t = img.dasm(pc)
                    except Exception: n = 2
                else:
                    parts = raw.split(b':', 1)
                    b = parts[1].split(b' ', 1)[0].split() if len(parts) > 1 else []
                    n = len(b) if b else 2
                    non_rom[pc] = non_rom.get(pc, 0) + 1
                length_cache[pc] = n
            prev_pc, prev_len = pc, n
    with open(prefix + '_exec_pcs.txt', 'w') as f:
        for pc in sorted(counts):
            f.write('%06x %d\n' % (pc, 1 if pc in jump_entries else 0))
    with open(prefix + '_hot.txt', 'w') as f:
        for pc in sorted(counts): f.write('%06x %d\n' % (pc, counts[pc]))
    with open(prefix + '_disp.txt', 'w') as f:
        for pc in sorted(jump_entries): f.write('%06x %d\n' % (pc, jump_entries[pc]))
    rom_pcs = sum(1 for pc in counts if 0 <= pc < prg_len)
    with open(prefix + '_stats.txt', 'w') as f:
        f.write('total traced instructions: %d\n' % total)
        f.write('unique PCs: %d (ROM: %d, non-ROM: %d)\n' % (len(counts), rom_pcs, len(counts) - rom_pcs))
        f.write('jump-target PCs: %d\n' % len(jump_entries))
        f.write('non-ROM PCs seen: %d distinct\n' % len(non_rom))
        f.write('top 30 by count:\n')
        for pc, c in sorted(counts.items(), key=lambda kv: -kv[1])[:30]:
            try: txt = img.dasm(pc)[1] if pc < prg_len else '?'
            except Exception: txt = '?'
            f.write('%06x %d %s\n' % (pc, c, txt))
    print('total', total, 'unique', len(counts), 'jump', len(jump_entries))

if __name__ == '__main__':
    main()
