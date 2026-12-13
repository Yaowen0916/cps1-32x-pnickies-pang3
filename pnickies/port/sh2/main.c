/* Pnickies 32X M3 — SH-2 runtime (master = translated 68000 program,
 * idle 0x9F2; slave = renderer + PWM OKI IRQ).
 * COMM: 0 pad1, 2 BGM cmd (seq<<8|cmd, MD acks), 4 OKI drum event
 * (MD->SH2, ack=clear; cpu_bad overwrites with bad PC + COMM6=0xBAD0),
 * 6 cpu_bad marker, 8 pad2, 10 lframes, 12 snd_count, 14 render_count.
 * Sound routing (analysis/SOUND.md): latch 0x800181 cmds, >=0x68 alias
 * mod 0x68; BGM 0x01-03/0x20-4B -> COMM2/Z80 YM2612 player;
 * SFX 0x04-17/0x50-67 -> PWM OKI; 0xF0/0xF7 stop all; rest dropped.
 * Private research only, do not distribute. */
#include "rt.h"
#include "mars.h"
#include "layout.h"
#include "render.h"
#include "pad.h"
#include "pwm.h"

Cpu C;
u32 nret;
u8 *m68_page[256];
volatile u32 vcount, lframes, logic_on, dbg_bad, gfx_bad, io_bad;
volatile u32 snd_count, snd_drop; volatile u8 snd_last;
static volatile u32 snd_q_drop;
static u8 snd_q[32]; static volatile u8 snd_q_head, snd_q_tail, snd_seq;
volatile u32 logic_missed_g;
static u8 io_shadow[0x200];
u16 io_cpsa_pub[16];
static u16 io_cpsb[16];
static volatile u8 in_logic;

void *memset(void *d, int c, unsigned n) { u8 *p = d; while (n--) *p++ = c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
static void fill32(u8 *d, u32 v, u32 n) { u32 *dd = (u32 *)d; for (n >>= 2; n; n--) *dd++ = v; }

void cpu_bad(u32 pc) { dbg_bad = pc | 0x80000000u; MARS_SYS_COMM6 = 0xBAD0; MARS_SYS_COMM4 = (u16)pc; for (;;) ; }
u32 nat_sw(u32 pc) { (void)pc; return 0xFFFFFFFEu; }
u8 *spanw(u32 a, u32 n) { (void)a; (void)n; return 0; }
const u8 *spanr(u32 a, u32 n) { (void)a; (void)n; return 0; }

static void cpsb_mul(void)
{
    u32 r = (io_cpsb[(0x146 - 0x140) / 2] & 0xFF) * io_cpsb[(0x144 - 0x140) / 2];
    io_cpsb[1] = (u16)r;
    io_shadow[0x142] = (u8)(r >> 8); io_shadow[0x143] = (u8)r;
}
static void io_wb(u32 a, u32 v)
{
    v &= 0xFF;
    if (a < 0x200) io_shadow[a] = (u8)v;
    if (a >= 0x100 && a < 0x120) {
        u16 *r = &io_cpsa_pub[(a - 0x100) >> 1];
        *r = (a & 1) ? (*r & 0xFF00) | v : (*r & 0xFF) | (v << 8);
        return;
    }
    if (a >= 0x140 && a < 0x180) {
        u16 *r = &io_cpsb[(a - 0x140) >> 1];
        *r = (a & 1) ? (*r & 0xFF00) | v : (*r & 0xFF) | (v << 8);
        cpsb_mul(); return;
    }
    if (a == 0x181) {
        snd_last = (u8)v; snd_count++;
        if (v != 0xFF) {
            u8 nh = (u8)((snd_q_head + 1) & 31);
            if (nh == snd_q_tail) snd_q_drop++;
            else { snd_q[snd_q_head] = (u8)v; snd_q_head = nh; }
        }
        return;
    }
    if (a == 0x189) { snd_count++; return; }
    if (a < 0x20 || a == 0x30 || (a >= 0x120 && a < 0x140)) return;
    io_bad++;
}
static void io_ww(u32 a, u32 v)
{
    v &= 0xFFFF;
    if (a >= 0x100 && a < 0x120) {
        io_cpsa_pub[(a - 0x100) >> 1] = (u16)v;
        io_shadow[a] = v >> 8; io_shadow[a + 1] = v; return;
    }
    if (a >= 0x140 && a < 0x180) {
        io_cpsb[(a - 0x140) >> 1] = (u16)v;
        io_shadow[a] = v >> 8; io_shadow[a + 1] = v; cpsb_mul(); return;
    }
    io_wb(a, v >> 8); io_wb(a + 1, v);
}
void slow_wb(u32 a, u32 v)
{
    u32 p = (a >> 16) & 0xFF;
    if (p == 0x80) { io_wb(a & 0xFFFF, v); return; }
    if (p == 0x90 || p == 0x91) { m68_page[p][a & 0xFFFF] = (u8)v; return; }
    gfx_bad++;
}
void slow_ww(u32 a, u32 v)
{
    u32 p = (a >> 16) & 0xFF;
    if (p == 0x80) { io_ww(a & 0xFFFF, v); return; }
    if (p == 0x90 || p == 0x91) { *(u16 *)(m68_page[p] + (a & 0xFFFF)) = (u16)v; return; }
    gfx_bad++;
}
void slow_wl(u32 a, u32 v)
{
    u32 p = (a >> 16) & 0xFF;
    if (p == 0x90 || p == 0x91) {
        u16 *q = (u16 *)(m68_page[p] + (a & 0xFFFF));
        q[0] = v >> 16; q[1] = v; return;
    }
    slow_ww(a, v >> 16); slow_ww(a + 2, v & 0xFFFF);
}

/* Send one COMM2 cmd and bounded-wait for MD ack so a stop+BGM pair
 * (or several cmds queued in one logic frame) all go out this vint
 * instead of one per frame = up to 16ms/cmd audible lag (M4). */
static int comm2_send(u8 cmd)
{
    for (volatile int i = 0; i < 60000; i++)
        if (MARS_SYS_COMM2 == 0) goto send;
    return 0;
send:
    snd_seq = (u8)(snd_seq + 1); if (!snd_seq) snd_seq = 1;
    MARS_SYS_COMM2 = (u16)((snd_seq << 8) | cmd);
    for (volatile int i = 0; i < 60000; i++)
        if (MARS_SYS_COMM2 == 0) return 1;
    return 0;
}
static void sound_drain(void)
{
    while (snd_q_tail != snd_q_head) {
        u8 cmd = snd_q[snd_q_tail];
        if (cmd == 0xF0 || cmd == 0xF7) {
            pwm_queue_stop_all();
            int ok = comm2_send(0xF0);
            snd_q_tail = (u8)((snd_q_tail + 1) & 31);
            if (!ok) break;
            continue;
        }
        if (cmd >= 0xF1) { snd_drop++; snd_q_tail = (u8)((snd_q_tail + 1) & 31); continue; }
        while (cmd >= 0x68) cmd = (u8)(cmd - 0x68);
        if ((cmd >= 0x04 && cmd <= 0x17) || (cmd >= 0x50 && cmd <= 0x67)) {
            pwm_queue_sfx(cmd);
            snd_q_tail = (u8)((snd_q_tail + 1) & 31);
            continue;
        }
        if (!((cmd >= 0x01 && cmd <= 0x03) || (cmd >= 0x20 && cmd <= 0x4B))) {
            snd_drop++; snd_q_tail = (u8)((snd_q_tail + 1) & 31); continue;
        }
        int ok = comm2_send(cmd);
        snd_q_tail = (u8)((snd_q_tail + 1) & 31);
        if (!ok) break;
    }
}
void master_vint(void)
{
    vcount++;
    if (!logic_on) return;
    if (in_logic) { logic_missed_g++; return; }
    in_logic = 1;
    render_snapshot(lframes + 1);
    pad_frame(io_shadow);
    C.irq = 2;
    cpu_run();
    lframes++;
    sound_drain();
    MARS_SYS_COMM10 = (u16)lframes;
    MARS_SYS_COMM12 = (u16)snd_count;
    MARS_SYS_COMM14 = (u16)render_count;
    in_logic = 0;
}
void master_hint(void) {} void master_pwm(void) {} void master_cmd(void) {}
void slave_vint(void) {} void slave_pwm(void) { pwm_irq(); }
void slave_dma(void) {} void slave_cmd(void) {}

static void map_pages(void)
{
    for (int i = 0; i < 256; i++) m68_page[i] = SD_GFX;
    for (int i = 0; i < 4; i++) m68_page[i] = (u8 *)(CART + C_PRG + (i << 16));
    m68_page[0x80] = io_shadow;
    m68_page[0x90] = SD_GFX;
    m68_page[0x91] = SD_GFX + 0x10000;
    m68_page[0xFF] = SD_WRAM;
}
void master_main(void)
{
    render_init_master();
    map_pages();
    fill32(SD_WRAM, 0, 0x10000);
    fill32(SD_GFX, 0, 0x20000);
    for (int i = 0; i < 0x200; i++) io_shadow[i] = 0xFF;
    io_shadow[0x1C] = 0xFC; io_shadow[0x1E] = 0xDF;
    for (int i = 0; i < 16; i++) io_cpsa_pub[i] = io_cpsb[i] = 0;
    C.s = 1; C.ipl = 7; C.a[7] = RL(0); C.ssp = C.a[7]; C.pc = RL(4); C.irq = 0; C.ran = 0;
    pwm_init();
    cpu_run();                       /* boot to idle 0x9F2 */
    lframes++;
    *(volatile u32 *)((u32)&logic_on | 0x20000000u) = 1;
    pwm_service();                   /* drum forwarding, never returns */
}
void slave_main(void)
{
    __asm__ volatile("mov #0x50,r0\n\tldc r0,sr" ::: "r0");  /* PWM IRQ on */
    render_slave_main();
}
