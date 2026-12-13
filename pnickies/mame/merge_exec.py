#!/usr/bin/env python3
"""Merge exec_pcs/hot/disp sets. Usage: merge_exec.py <out_prefix> <in_prefix>...
Reads <in>_exec_pcs.txt/_hot.txt/_disp.txt, writes merged + diff summary to stdout.
"""
import sys
def load(p, suffix):
    d = {}
    try:
        for l in open(p + suffix):
            a, b = l.split(); d[int(a, 16)] = d.get(int(a, 16), 0) + int(b)
    except FileNotFoundError:
        pass
    return d
def main():
    out, ins = sys.argv[1], sys.argv[2:]
    execs, hots, disps = {}, {}, {}
    for p in ins:
        e = load(p, '_exec_pcs.txt'); h = load(p, '_hot.txt'); d = load(p, '_disp.txt')
        new = [pc for pc in e if pc not in execs]
        print('%s: unique=%d new_vs_prev=%d total_insns=%d' % (p, len(e), len(new), sum(h.values())))
        for pc, f in e.items(): execs[pc] = max(execs.get(pc, 0), f)
        for pc, c in h.items(): hots[pc] = hots.get(pc, 0) + c
        for pc, c in d.items(): disps[pc] = disps.get(pc, 0) + c
    with open(out + '_exec_pcs.txt', 'w') as f:
        for pc in sorted(execs): f.write('%06x %d\n' % (pc, execs[pc]))
    with open(out + '_hot.txt', 'w') as f:
        for pc in sorted(hots): f.write('%06x %d\n' % (pc, hots[pc]))
    with open(out + '_disp.txt', 'w') as f:
        for pc in sorted(disps): f.write('%06x %d\n' % (pc, disps[pc]))
    print('merged unique=%d jump=%d total_insns=%d' % (len(execs), len(disps), sum(hots.values())))
    for th in (100, 1000, 10000, 100000, 1000000):
        print('hot>=%d: %d' % (th, sum(1 for c in hots.values() if c >= th)))
if __name__ == '__main__':
    main()
