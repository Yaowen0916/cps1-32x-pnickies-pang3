/* 32X hardware registers used by the KotR M8 skeleton (SH-2 view,
 * cache-through). Register addresses are the standard 32X map, same values
 * as WoF_32X p1/sh2/mars.h (read-only reference). Extends the M7 skeleton
 * header (work/m7sh2/include/mars.h) with CRAM/FB/COMM8-14 for M8. */
#ifndef KOTR_MARS_H
#define KOTR_MARS_H
#include <stdint.h>
#define MARS_SYS_INTMSK     (*(volatile uint16_t *)0x20004000)
#define MARS_SYS_COMM0      (*(volatile uint16_t *)0x20004020)
#define MARS_SYS_COMM2      (*(volatile uint16_t *)0x20004022)
#define MARS_SYS_COMM4      (*(volatile uint16_t *)0x20004024)
#define MARS_SYS_COMM6      (*(volatile uint16_t *)0x20004026)
#define MARS_SYS_COMM8      (*(volatile uint16_t *)0x20004028)
#define MARS_SYS_COMM10     (*(volatile uint16_t *)0x2000402A)
#define MARS_SYS_COMM12     (*(volatile uint16_t *)0x2000402C)
#define MARS_SYS_COMM14     (*(volatile uint16_t *)0x2000402E)
#define MARS_VDP_DISPMODE   (*(volatile uint16_t *)0x20004100)
#define MARS_VDP_FBCTL      (*(volatile uint16_t *)0x2000410A)
#define MARS_CRAM           (*(volatile uint16_t *)0x20004200)
#define MARS_FRAMEBUFFER    (*(volatile uint16_t *)0x24000000)
#define MARS_VDP_PRIO_32X   0x0080
#define MARS_VDP_MODE_256   0x0001      /* packed pixel, 320x224 */
#define MARS_VDP_VBLK       0x8000
#define MARS_VDP_FEN        0x0002
#define MARS_VDP_FS         0x0001
#endif
