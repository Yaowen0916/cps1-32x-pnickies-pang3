/* Pnickies 32X M3 SDRAM layout (256KB @0x06000000):
 *  0x06000000-0x06000FFF stacks (master top 0x800, slave 0x1000)
 *  0x06001000-0x06007FFF lo: vectors/runtime/render/pwm/bss (link 0x7000)
 *  0x06008000-0x06027FFF gfx RAM backing pages 0x90/0x91 (0x20000)
 *  0x06028000-0x06037FFF arcade WRAM page 0xFF (64KB)
 *  0x06038000-0x0603FFFF render packets / PWM queues / handshake
 * Cart (SH-2 view 0x02000000): BGM 0x20000, prg 0x80000 (256KB),
 * gfx packed4 0xC0000 (2MB), translated code 0x2C0000, OKI 0x320000.
 * Private research only, do not distribute. */
#ifndef PN_LAYOUT_H
#define PN_LAYOUT_H
#define SD_GFX   ((u8 *)0x06008000)
#define SD_WRAM  ((u8 *)0x06028000)
#define CART     0x02000000u
#define C_PRG    0x080000u
#define C_GFX    0x0C0000u
#define C_OKI    0x320000u
#endif
