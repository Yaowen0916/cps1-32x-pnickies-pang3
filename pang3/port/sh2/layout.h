/* Pang!3 32X M3 layout. SSF 8MB cart, 512KB slots:
 * slots 0-4 fixed identity banks 0-4 (0x000000-0x27FFFF):
 *   0x000000 md boot, 0x006000 Z80 player, 0x008000 SH-2 lo,
 *   0x010000 BGM blob 263802B, 0x058000 prg 1MB,
 *   0x158000 translated rom (~802KB), 0x220000 OKI pack 306014B.
 * slots 5-7 = gfx window (cart 0x280000/0x300000/0x380000), LRU of
 * gfx_packed4 banks 5-12 (gfx bank b at file 0x280000+b*0x80000);
 * switched by MD on slave request via COMM14 (see render.c/boot.s).
 * SDRAM: stacks 0x06000000, lo 0x06001000-0x7FFF, gfx backing
 * 0x06008000-0x27FFF (pages 90/91; page 92 aliases page 90 for the
 * boot RAM test), WRAM 0x06028000-0x37FFF, packets 0x26038000.
 * Private research only, do not distribute. */
#ifndef P3_LAYOUT_H
#define P3_LAYOUT_H
#define SD_GFX   ((u8 *)0x06008000)
#define SD_WRAM  ((u8 *)0x06028000)
#define CART     0x02000000u
#define C_PRG    0x058000u
#define C_OKI    0x220000u
#define C_GFXWIN 0x280000u   /* M4 gfx LZ blob base (index+chunks) */
#endif
