"""Pnickies host renderer (M3): CPS-B layout proven vs MAME snapshots.
gfxram bases (CPS-A regs): obj 0x0000/0x4000 double, s1 0x8000, s2 0xC000,
s3 0x10000, palette 0x14000 (4 pages x 512 entries: obj0 s1 1 s2 2 s3 3),
rowscroll/other 0x15800. Scroll regs s1 ffc0/0100 s2 ffc0/0300 s3 ffc0/0700:
x=c*ts-(sx+64), y=r*ts-(sy+16). Tiles: s2/obj 16x16 code direct, s3 32x32
code direct, s1 8x8 = 64B unit left half (code*64, group stride 2).
Blank codes s1 0x20 s2 0x1800 s3 0xC00. Order s3,s2,obj(rev),s1.
Private research only."""
import struct,sys
from PIL import Image
gfx=open('../work/gfx_packed4.bin','rb').read()
def pen(code,ts,x,y):
 if ts==16: off=code*128+y*8+x//2
 elif ts==32: off=code*512+y*16+x//2
 else: off=code*64+y*8+x//2
 b=gfx[off]; return b>>4 if x%2==0 else b&15
def render(path,out=None):
 g=open(path,'rb').read(); pal=struct.unpack_from('>2048H',g,0x14000)
 img=Image.new('RGB',(384,224),(0,0,0)); px=img.load()
 def blit(code,at,page,x,y,ts):
  for yy in range(ts):
   for xx in range(ts):
    sx=ts-1-xx if at&0x20 else xx; sy=ts-1-yy if at&0x40 else yy
    p=pen(code,ts,sx,sy)
    if p==15: continue
    v=pal[page*512+(at&31)*16+p]; X,Y=x+xx,y+yy
    if 0<=X<384 and 0<=Y<224: px[X,Y]=(((v>>8)&15)*17,((v>>4)&15)*17,(v&15)*17)
 for r in range(64):
  for c in range(64):
   idx=(r&7)+((c&63)<<3)+((r&0x38)<<6); code,at=struct.unpack_from('>HH',g,0x10000+idx*4)
   if code!=0xc00: blit(code,at,3,c*32,r*32-1808,32)
 for r in range(64):
  for c in range(64):
   idx=(r&15)+((c&63)<<4)+((r&0x30)<<6); code,at=struct.unpack_from('>HH',g,0xc000+idx*4)
   if code!=0x1800 and at!=0xffff: blit(code&0x7fff,at,2,c*16,r*16-784,16)
 ents=[struct.unpack_from('>HHHH',g,0x4000+i*8) for i in range(256)]
 for x,y,code,at in reversed(ents):
  if (x,y,code,at)==(0,0,0,0): continue
  nx=((at>>8)&15)+1 if at&0xff00 else 1; ny=((at>>12)&15)+1 if at&0xff00 else 1
  for j in range(ny):
   for i in range(nx):
    tc=code
    if at&0xff00:
     cx=((code+(nx-1-i))&0xf) if at&0x20 else ((code+i)&0xf)
     cy=0x10*(ny-1-j) if at&0x40 else 0x10*j; tc=(code&~0xf)+cx+cy
    blit(tc&0x7fff,at,0,((x+i*16)&0x1ff)-64,((y+j*16)&0x1ff)-16,16)
 for r in range(64):
  for c in range(64):
   idx=(r&0x1f)+(c<<5)+((r&0x20)<<6); code,at=struct.unpack_from('>HH',g,0x8000+idx*4)
   if code!=0x20: blit(code,at,1,c*8,r*8-272,8)
 if out: img.save(out)
 return img
if __name__=='__main__':
 for f,snap in [(600,'frame0000.png'),(900,'frame0001.png'),(3600,'frame0002.png')]:
  im=render(f'/tmp/pn_{f}.bin',f'/tmp/pn_final_{f}.png')
  ref=Image.open(f'mamecap/snap/{snap}').convert('RGB')
  a=list(im.getdata()); b=list(ref.getdata())
  print(f,'match',sum(x==y for x,y in zip(a,b)),'/',len(a),f"{sum(x==y for x,y in zip(a,b))/len(a)*100:.2f}%")
