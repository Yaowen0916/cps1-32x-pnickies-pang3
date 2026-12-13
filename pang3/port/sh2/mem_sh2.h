/* SH-2 memory map for translated program (KotR M9 interface, pnick layout). */
extern u8 *m68_page[256];
void slow_wb(u32 a, u32 v); void slow_ww(u32 a, u32 v); void slow_wl(u32 a, u32 v);
#define SLOWPG(a) __builtin_expect((s8)((a) >> 16) != -1, 0)
#ifndef NOCONSTPG
#define NOCONSTPG 0
#endif
#define WRAM_BASE ((u8 *)0x06028000)
#define PG(a) ((NOCONSTPG==0 && __builtin_constant_p(a) && (((a) >> 16) & 0xFF) == 0xFF) ? WRAM_BASE + ((a) & 0xFFFF) : m68_page[((a) >> 16) & 0xFF] + ((a) & 0xFFFF))
#define MI RTI
MI u32 RB(u32 a) { return *(volatile u8 *)PG(a); }
MI u32 RW(u32 a) { return *(u16 *)PG(a); }
MI u32 RL(u32 a) { u8 *p = PG(a); return ((u32) * (u16 *)p << 16) | *(u16 *)(p + 2); }
MI void WB(u32 a, u32 v) { if (SLOWPG(a)) slow_wb(a, v); else *PG(a) = v; }
MI void WW(u32 a, u32 v) { if (SLOWPG(a)) slow_ww(a, v); else *(u16 *)PG(a) = v; }
MI void WL(u32 a, u32 v) { if (SLOWPG(a)) slow_wl(a, v); else { u8 *p = PG(a); *(u16 *)p = v >> 16; *(u16 *)(p + 2) = v; } }
