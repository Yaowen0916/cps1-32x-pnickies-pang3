#!/usr/bin/env python3
import sys,os
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','tools'))
import m68k
trace,prefix=sys.argv[1],sys.argv[2]
prg=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','work','prg.bin'),'rb').read()
img=m68k.Image(prg); plen=len(prg)
counts={}; jumps={}; lens={}; total=0; prev=-1; prevlen=0
with open(trace,'rb',buffering=1<<20) as f:
 for raw in f:
  # format: "PC: opcode  disasm" PC hex variable width
  c=raw.find(b':')
  if c<=0 or c>8: continue
  try: pc=int(raw[:c],16)
  except ValueError: continue
  total+=1; counts[pc]=counts.get(pc,0)+1
  if prev>=0 and pc!=(prev+prevlen)&0xffffff: jumps[pc]=jumps.get(pc,0)+1
  n=lens.get(pc)
  if n is None:
   n=img.dasm(pc)[0] if pc<plen else 2; lens[pc]=n
  prev,prevlen=pc,n
with open(prefix+'_exec_pcs.txt','w') as f:
 for pc in sorted(counts): f.write('%06x %d\n'%(pc,1 if pc in jumps else 0))
with open(prefix+'_hot.txt','w') as f:
 for pc in sorted(counts): f.write('%06x %d\n'%(pc,counts[pc]))
with open(prefix+'_disp.txt','w') as f:
 for pc in sorted(jumps): f.write('%06x %d\n'%(pc,jumps[pc]))
with open(prefix+'_stats.txt','w') as f:
 f.write('total traced instructions: %d\nunique PCs: %d (ROM: %d, non-ROM: %d)\njump-target PCs: %d\ntop 30 by count:\n'%(total,len(counts),sum(1 for p in counts if p<plen),sum(1 for p in counts if p>=plen),len(jumps)))
 for pc,c in sorted(counts.items(),key=lambda kv:-kv[1])[:30]:
  f.write('%06x %d %s\n'%(pc,c,img.dasm(pc)[1] if pc<plen else '?'))
print('total',total,'unique',len(counts),'jump',len(jumps))
