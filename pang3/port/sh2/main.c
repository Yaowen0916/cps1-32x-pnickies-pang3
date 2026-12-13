/* Pang!3 32X M3 — SH-2 runtime (master = translated 68000 program,
 * idle 0x2091C with catch-up tick semantics, M2; slave = renderer +
 * PWM OKI IRQ). SSF 8MB: slots 0-4 fixed, slots 5-7 gfx window
 * switched by MD on slave request (COMM14); master parks in CMD
 * handler (COMM12 ack) while MD flips RV/SSF regs.
 * COMM: 0 pad1, 2 BGM/fade/tempo cmd (seq<<8|cmd, MD acks),
 * 4 OKI drum event (cpu_bad overwrites + COMM6=0xBAD0), 6 bad marker,
 * 8 pad2, 10 lframes, 12 SSF park ack, 14 SSF switch request.
 * Sound routing (analysis/SOUND.md routing.csv): latch 0x800181;
 * BGM 01-06/08/09/0A/0C/0D/10-15 -> COMM2/Z80 player (tick halved);
 * SFX 78 cmds -> PWM events (multi-trigger delays scheduled here);
 * F0/F7 stop all; F8 fade-in/F9 fade-out/FA tempo -> Z80 player;
 * rest drop+count. EEPROM 93C46 at 0x80017A emulated in RAM starting
 * all-FFFF (game writes defaults, M2 proof); NOT persistent across
 * power-off (no SRAM on SSF cart) — settings/high scores reset.
 * Private research only, do not distribute. */
#include "rt.h"
#include "mars.h"
#include "layout.h"
#include "render.h"
#include "pad.h"
#include "pwm.h"
#include "sfx_tab.h"

Cpu C;
u32 nret;
u8 *m68_page[256];
volatile u32 vcount, lframes, logic_on, dbg_bad, gfx_bad, io_bad;
volatile u32 snd_count, snd_drop; volatile u8 snd_last;
volatile u32 catchup_count, ee_reads, ee_writes;
static volatile u32 snd_q_drop;
static u8 snd_q[32]; static volatile u8 snd_q_head, snd_q_tail, snd_seq;
volatile u32 logic_missed_g;
static u8 io_shadow[0x200];
u16 io_cpsa_pub[16];
u16 io_prio_pub;
static u16 io_cpsb[32];
static volatile u8 in_logic;

void *memset(void *d, int c, unsigned n) { u8 *p = d; while (n--) *p++ = c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
static void fill32(u8 *d, u32 v, u32 n) { u32 *dd = (u32 *)d; for (n >>= 2; n; n--) *dd++ = v; }

void cpu_bad(u32 pc) { dbg_bad = pc | 0x80000000u; MARS_SYS_COMM6 = 0xBAD0; MARS_SYS_COMM4 = (u16)pc; for (;;) ; }
u32 nat_sw(u32 pc) { (void)pc; return 0xFFFFFFFEu; }
u8 *spanw(u32 a, u32 n) { (void)a; (void)n; return 0; }
const u8 *spanr(u32 a, u32 n) { (void)a; (void)n; return 0; }

/* ---- EEPROM 93C46 (64x16 Microwire), ported from harness (M2) ---- */
static u16 eeprom[64];
static int ee_cs, ee_clk, ee_di, ee_do = 1, ee_we;
static int ee_bits, ee_mode, ee_addr;
static u32 ee_shift;
static u16 ee_out; static int ee_out_bits;
static void ee_write(u16 v)
{
    int cs = (v >> 7) & 1, clk = (v >> 6) & 1; ee_di = v & 1;
    if (cs && !ee_cs) { ee_bits = 0; ee_shift = 0; ee_mode = 0; ee_do = 1; }
    if (!cs && ee_cs) {
        if (ee_mode == 2 && ee_bits >= 26 && ee_we) {
            eeprom[ee_addr] = ee_shift & 0xFFFF; ee_writes++;
        } else if (ee_mode == 3 && ee_we) {
            eeprom[ee_addr] = 0xFFFF; ee_writes++;
        }
        ee_mode = 0; ee_do = 1;
    }
    if (cs && clk && !ee_clk) {
        if (ee_mode == 1) {
            if (ee_out_bits > 0) { ee_do = (ee_out >> 15) & 1; ee_out <<= 1; ee_out_bits--; }
            else ee_do = 1;
        } else {
            ee_shift = (ee_shift << 1) | ee_di; ee_bits++;
            if (ee_bits == 10) {
                int op = (ee_shift >> 6) & 3, addr = ee_shift & 0x3F;
                ee_addr = addr;
                if (op == 2) { ee_mode = 1; ee_reads++; ee_out = eeprom[addr]; ee_out_bits = 16; }
                else if (op == 1) ee_mode = 2;
                else if (op == 3) ee_mode = 3;
                else { if ((addr >> 4) == 3) ee_we = 1; else if ((addr >> 4) == 0) ee_we = 0; ee_mode = 4; }
            }
        }
    }
    ee_cs = cs; ee_clk = clk;
    io_shadow[0x17A] = 0; io_shadow[0x17B] = (u8)ee_do;  /* DO readback */
}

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
        if (a == 0x17A || a == 0x17B) {
            static u16 ee_v;
            ee_v = (a & 1) ? (ee_v & 0xFF00) | v : (ee_v & 0xFF) | (v << 8);
            if (a & 1) ee_write(ee_v);
            return;
        }
        u16 *r = &io_cpsb[(a - 0x140) >> 1];
        *r = (a & 1) ? (*r & 0xFF00) | v : (*r & 0xFF) | (v << 8);
        if (a == 0x166 || a == 0x167) io_prio_pub = io_cpsb[(0x166 - 0x140) >> 1];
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
    if (a == 0x17A) { io_shadow[0x17A] = v >> 8; io_shadow[0x17B] = v; ee_write((u16)v); return; }
    if (a >= 0x100 && a < 0x120) {
        io_cpsa_pub[(a - 0x100) >> 1] = (u16)v;
        io_shadow[a] = v >> 8; io_shadow[a + 1] = v; return;
    }
    if (a >= 0x140 && a < 0x180) {
        io_cpsb[(a - 0x140) >> 1] = (u16)v;
        io_shadow[a] = v >> 8; io_shadow[a + 1] = v;
        if (a == 0x166) io_prio_pub = (u16)v;
        cpsb_mul(); return;
    }
    io_wb(a, v >> 8); io_wb(a + 1, v);
}
void slow_wb(u32 a, u32 v)
{
    u32 p = (a >> 16) & 0xFF;
    if (p == 0x80) { io_wb(a & 0xFFFF, v); return; }
    if (p == 0x90 || p == 0x91 || p == 0x92) { m68_page[p][a & 0xFFFF] = (u8)v; return; }
    gfx_bad++;
}
void slow_ww(u32 a, u32 v)
{
    u32 p = (a >> 16) & 0xFF;
    if (p == 0x80) { io_ww(a & 0xFFFF, v); return; }
    if (p == 0x90 || p == 0x91 || p == 0x92) { *(u16 *)(m68_page[p] + (a & 0xFFFF)) = (u16)v; return; }
    gfx_bad++;
}
void slow_wl(u32 a, u32 v)
{
    u32 p = (a >> 16) & 0xFF;
    if (p == 0x90 || p == 0x91 || p == 0x92) {
        u16 *q = (u16 *)(m68_page[p] + (a & 0xFFFF));
        q[0] = v >> 16; q[1] = v; return;
    }
    slow_ww(a, v >> 16); slow_ww(a + 2, v & 0xFFFF);
}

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
/* scheduled SFX events (multi-trigger sequences, delay in frames) */
static struct { u8 phrase, chanvol; u16 due; } sched[32];
static int sched_n;
static void sched_tick(void)
{
    int i = 0;
    while (i < sched_n) {
        if (sched[i].due == 0) {
            pwm_queue_event(sched[i].phrase, sched[i].chanvol);
            sched[i] = sched[--sched_n];
        } else { sched[i].due--; i++; }
    }
}
static int is_bgm(u8 c)
{
    return (c >= 0x01 && c <= 0x06) || c == 0x08 || c == 0x09 ||
           c == 0x0A || c == 0x0C || c == 0x0D || (c >= 0x10 && c <= 0x15);
}
static void sound_drain(void)
{
    sched_tick();
    while (snd_q_tail != snd_q_head) {
        u8 cmd = snd_q[snd_q_tail];
        if (cmd == 0xF0 || cmd == 0xF7) {
            pwm_queue_stop_all(); sched_n = 0;
            int ok = comm2_send(0xF0);
            snd_q_tail = (u8)((snd_q_tail + 1) & 31);
            if (!ok) break;
            continue;
        }
        if (is_bgm(cmd) || cmd == 0xF8 || cmd == 0xF9 || cmd == 0xFA) {
            int ok = comm2_send(cmd);
            snd_q_tail = (u8)((snd_q_tail + 1) & 31);
            if (!ok) break;
            continue;
        }
        if (sfx_tab[cmd].n) {
            for (int k = 0; k < sfx_tab[cmd].n; k++) {
                const void *e = &sfx_pool[sfx_tab[cmd].off + k];
                u8 phrase = ((const u8 *)e)[0], chanvol = ((const u8 *)e)[1];
                u16 delay = *(const u16 *)((const u8 *)e + 2);
                if (delay == 0) pwm_queue_event(phrase, chanvol);
                else if (sched_n < 32) {
                    sched[sched_n].phrase = phrase;
                    sched[sched_n].chanvol = chanvol;
                    sched[sched_n].due = delay;
                    sched_n++;
                }
            }
            snd_q_tail = (u8)((snd_q_tail + 1) & 31);
            continue;
        }
        snd_drop++;
        snd_q_tail = (u8)((snd_q_tail + 1) & 31);
    }
}
/* idle 0x2091C catch-up tick condition (M2): FF8B4C==0 && FF8B53!=0
 * && (s8)FF8B5A<=2 -> resume immediately without IRQ to run tick */
static int tick_condition(void)
{
    return SD_WRAM[0x8B4C] == 0 && SD_WRAM[0x8B53] != 0 &&
           (s8)SD_WRAM[0x8B5A] <= 2;
}
static void cpu_frame(void)
{
    cpu_run();
    for (int k = 0; k < 8 && tick_condition(); k++) {
        catchup_count++;
        cpu_run();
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
    cpu_frame();
    lframes++;
    sound_drain();
    MARS_SYS_COMM10 = (u16)lframes;
    in_logic = 0;
}
void master_hint(void) {} void master_pwm(void) {}
/* SSF park: MD is about to flip RV + SSF regs (cart unavailable).
 * Mask VINT (level12 would otherwise run logic from cart mid-switch),
 * ack on COMM12, wait release. rte restores SR. */
void master_cmd(void)
{
    __asm__ volatile("mov #0xF0,r0\n\tldc r0,sr" ::: "r0");
    MARS_SYS_COMM12 = 0xA55A;
    while (MARS_SYS_COMM12 != 0xFFFE) ;
    MARS_SYS_COMM12 = 0;
}
void slave_vint(void) {} void slave_pwm(void) { pwm_irq(); }
void slave_dma(void) {} void slave_cmd(void) {}

static void map_pages(void)
{
    for (int i = 0; i < 256; i++) m68_page[i] = SD_GFX;
    for (int i = 0; i < 16; i++) m68_page[i] = (u8 *)(CART + C_PRG + (i << 16));
    m68_page[0x80] = io_shadow;
    m68_page[0x90] = SD_GFX;
    m68_page[0x91] = SD_GFX + 0x10000;
    m68_page[0x92] = SD_GFX;   /* alias page90: boot RAM test only (M2) */
    m68_page[0xFF] = SD_WRAM;
}
void master_main(void)
{
    render_init_master();
    map_pages();
    fill32(SD_WRAM, 0, 0x10000);
    fill32(SD_GFX, 0, 0x20000);
    for (int i = 0; i < 0x200; i++) io_shadow[i] = 0xFF;
    for (int i = 0; i < 16; i++) io_cpsa_pub[i] = io_cpsb[i] = 0;
    for (int i = 0; i < 64; i++) eeprom[i] = 0xFFFF;
    io_shadow[0x17A] = 0; io_shadow[0x17B] = 1;
    C.s = 1; C.ipl = 7; C.a[7] = RL(0); C.ssp = C.a[7]; C.pc = RL(4); C.irq = 0; C.ran = 0;
    pwm_init();
    cpu_frame();                     /* boot to idle 0x2091C */
    lframes++;
    *(volatile u32 *)((u32)&logic_on | 0x20000000u) = 1;
    pwm_service();                   /* drum forwarding, never returns */
}
void slave_main(void)
{
    __asm__ volatile("mov #0x50,r0\n\tldc r0,sr" ::: "r0");  /* PWM IRQ on */
    render_slave_main();
}
