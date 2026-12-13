/* Pnickies 32X renderer: CPS-B layers -> 32X packed-pixel FB, 384->320
 * horizontal 5/6 squeeze (dest x -> src x*6/5; both playfields stay
 * visible, no crop). Layout/palette pages proven vs MAME snapshots
 * (host_render.py, 98.1% pixel match): obj page0, s1 page1, s2 page2,
 * s3 page3; order s3,s2,obj(reverse),s1. */
#ifndef P3_RENDER_H
#define P3_RENDER_H
#include "rt.h"
/* packet in cache-through SDRAM: master snapshots, slave renders */
#define PKT_BASE 0x26038000u
#define PKT_SIZE 0x3800u
typedef struct {
    u32 seq;
    s16 s1x, s1y, s2x, s2y, s3x, s3y;   /* tile origins (screen px) */
    u32 pal_hash;                       /* master-computed */
    u16 prio;                           /* CPS-B 0x800166 */
    u16 pad_;
    u16 obj[256 * 4];
    u16 s2[25 * 15 * 2];
    u16 s3[13 * 8 * 2];
    u16 s1[49 * 29 * 2];
    u16 pal[2048];
    u8 pal_chg[256];   /* bitmap of pal entries changed since slave ack */
} Packet;
/* M5 single-packet pipeline: master overwrites the one packet with
 * the newest snapshot whenever the slave is not copying it; slave
 * copies it to cached SDRAM (PKT_COPY, in the former second packet
 * slot) and renders from the copy. This fixes the M3/M4 double
 * packet flaw where the slave alternately rendered the newest and
 * then a stale packet (display went backwards every other flip),
 * and repeated layer/obj reads hit cache instead of cache-through.
 * Packet is 14020 B (fields are u16 counts); PKT_SIZE 0x3800. */
#define PKT_COPY ((Packet *)0x0603B800u)
#define PKT_COPY_BYTES 14024u
#define PKT(i) ((Packet *)(PKT_BASE + (i) * PKT_SIZE))
/* handshake words (cache-through) */
#define HS_SEQ(i)   (*(volatile u32 *)(0x2603F000u + (i) * 4))  /* published seq, 0=free */
#define HS_DONE     (*(volatile u32 *)0x2603F008u)
#define HS_COPYING  (*(volatile u32 *)0x2603F00Cu)
#define HS_PAL_ACK  (*(volatile u32 *)0x2603F010u)
void render_init_master(void);   /* VDP mode, clear both FBs */
void render_snapshot(u32 seq);   /* master vint: gfx RAM -> free packet */
void render_slave_main(void);    /* never returns */
extern volatile u32 render_count, flip_count, slot_used, slot_overflow;
extern volatile u32 snap_count, snap_skip, gfx_bad_code;
extern volatile u32 dirty_cells, full_renders, full_pal, full_org;
extern volatile u32 prof_hash, prof_dirty, prof_draw, prof_flip, prof_wait;
extern volatile u32 dirty_s3, dirty_s2, dirty_s1, dirty_obj;
extern volatile u32 ssf_switches, ssf_test_ok, ssf_test_bad, ssf_timeout;
#endif
