/* Pnickies (CPS1 12MHz) host harness for translated 68000 C.
 * Private research only. Adapted from kotr-32x harness (M5).
 * Scheduler (same Capcom family as KotR, shifted): scan 0x9C6 clr VBlank
 * flag $FF0156, 0x9D2 SR=2600 / tst flag / state>=4 -> 0xA06 dispatch,
 * 0x9E6 SR=2000 IRQ window, dbra; empty scan falls to 0x9F2 which calls
 * 0xE58 (idempotent sprite-RAM fill at $90A000) then bra 0x9C6.
 * IDLE candidate = 0x9F2. With IDLE_PC disabled in prog_single.c the
 * harness longjmps out of TRACE at 0x9F2 and resumes at 0x9C6 (skipping
 * the E58 fill: stub, gfx-RAM only, no readback expected). With an
 * IDLE_PC=0x9F2 build, cpu_run() returns there and resume executes the
 * fill once per frame via the R_ label. Both modes supported: if
 * cpu_run() returns normally, C.pc must be 0x9F2.
 * IRQ2 handler 0xB6A, main task 0x3F50, task table $FF0056 stride 0x10.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <time.h>
#include "rt.h"

Cpu C;
u32 nret;
unsigned long rcalls[1024];

static u8 rom[0x100000];
static u8 page80[0x10000];
static u8 gfx[0x30000];           /* 0x900000-0x92FFFF */
static u8 wram[0x10000];
static unsigned long long n_read[256], n_write[256];
static unsigned long long io_writes_181, io_writes_189;
static u8 snd_last_181, snd_last_189;
static u16 cpsb_144, cpsb_146;
static unsigned long long mul_reads;
static u32 unmapped_first[16]; static int unmapped_n;
static unsigned long long unmapped_count;

static u8 *backing(u32 a, int write)
{
    a &= 0xFFFFFF;
    if (a < 0x100000) return write ? NULL : rom + a;
    if ((a >> 16) == 0x80) return page80 + (a & 0xFFFF);
    if (a >= 0x900000 && a < 0x930000) return gfx + (a - 0x900000);
    if ((a >> 16) == 0xFF) return wram + (a & 0xFFFF);
    return NULL;
}
static void note_unmapped(u32 a)
{
    unmapped_count++;
    for (int i = 0; i < unmapped_n; i++) if (unmapped_first[i] == a) return;
    if (unmapped_n < 16) unmapped_first[unmapped_n++] = a;
}
/* Input stub: active-low released 0xFF. CPS1 system port $800018:
 * bit0 coin1, bit4 start1 (KotR-verified guess); $80001E bit3 is polled
 * in IRQ handler 0xBE4 (wait loop) -- 0xFF passes it. Optional pulses. */
static int frame_no;
static int coin_frame = -1, start_frame = -1, pulse_len = 6;
static int play_from = -1;  /* gameplay input pattern start frame */
static u8 input_byte(u32 a)
{
    u8 v = 0xFF;
    if (a == 0x800018) {
        if (coin_frame >= 0 && frame_no >= coin_frame && frame_no < coin_frame + pulse_len) v &= ~0x01;
        if (start_frame >= 0 && frame_no >= start_frame && frame_no < start_frame + pulse_len) v &= ~0x10;
        if (play_from >= 0 && frame_no >= play_from) {
            int g = frame_no - play_from;
            if (g % 3600 == 0 && g > 0) v &= ~0x01;       /* continue coin */
            if (g % 3600 == 120 && g > 0) v &= ~0x10;     /* continue start */
        }
    }
    /* P1 port guess $800000 low byte / $800001: CPS1 IN1 layout varies;
       pattern applied to both bytes' low bits, labelled stub. */
    if (play_from >= 0 && frame_no >= play_from && (a == 0x800000 || a == 0x800001)) {
        int g = frame_no - play_from;
        int phase = (g / 90) % 4;
        if (phase == 0) v &= ~0x04;        /* left-ish */
        else if (phase == 1) v &= ~0x08;   /* right-ish */
        else if (phase == 2) v &= ~0x02;   /* down-ish */
        if (g % 45 == 0) v &= ~0x10;       /* button1-ish */
        if (g % 45 == 22) v &= ~0x20;      /* button2-ish */
    }
    return v;
}
u8 host_rb(u32 a)
{
    a &= 0xFFFFFF; n_read[a >> 16]++;
    if (a >= 0x800000 && a < 0x800020) return input_byte(a);
    if (a == 0x800142) { mul_reads++; return (u8)(((cpsb_146 * cpsb_144) & 0xFFFF) >> 8); }
    if (a == 0x800143) { mul_reads++; return (u8)((cpsb_146 * cpsb_144) & 0xFF); }
    u8 *p = backing(a, 0);
    if (!p) { note_unmapped(a); return 0xFF; }
    return *p;
}
u16 host_rw(u32 a) { return (host_rb(a) << 8) | host_rb(a + 1); }
u32 host_rl(u32 a) { return ((u32)host_rw(a) << 16) | host_rw(a + 2); }
void host_wb(u32 a, u32 v)
{
    a &= 0xFFFFFF; v &= 0xFF; n_write[a >> 16]++;
    if (a == 0x800181) { io_writes_181++; snd_last_181 = v; }
    if (a == 0x800189) { io_writes_189++; snd_last_189 = v; }
    u8 *p = backing(a, 1);
    if (!p) { if (a >= 0x100000) note_unmapped(a); return; }
    *p = v;
}
void host_ww(u32 a, u32 v)
{
    a &= 0xFFFFFF; v &= 0xFFFF;
    if (a == 0x800144) cpsb_144 = v;
    if (a == 0x800146) cpsb_146 = v;
    host_wb(a, v >> 8); host_wb(a + 1, v);
}
void host_wl(u32 a, u32 v) { host_ww(a, v >> 16); host_ww(a + 2, v); }
u8 *host_wram(void) { return wram; }
u8 *host_spanw(u32 a, u32 n) { (void)a; (void)n; return NULL; }
const u8 *host_spanr(u32 a, u32 n) { (void)a; (void)n; return NULL; }
u32 nat_sw(u32 pc) { fprintf(stderr, "nat_sw stub called pc=%06X\n", pc); return 0; }
void dlog(u32 pc) { (void)pc; }

#define IDLE_PC_CANDIDATE 0x9F2
#define IDLE_RESUME 0x9C6
static jmp_buf jb;
enum { RUN_IDLE = 1, RUN_BAD, RUN_BUDGET, RUN_WALL };
static u32 bad_pc, resume_pc;
static unsigned long long insns_total, insns_frame, budget_frame = 4000000ULL;
static unsigned long long idle_hits, scan_hits, dispatch_hits, irq_hits;
static u8 seen[0x100000];
static unsigned long long pc_counts[0x100000];
static u32 first_order[0x100000]; static int first_n;
static u32 ring[64]; static int ring_i;
static struct timespec t_start; static double wall_limit = 120.0;
static const struct { u32 pc; const char *name; } milestones[] = {
    {0x89A,"reset"},{0x944,"jmp RAM test 133CE"},{0x94A,"init"},{0x966,"SR=2000"},
    {0x974,"create main task trap"},{0x9BC,"scheduler entry"},{0x9C6,"scan"},
    {0xA06,"task dispatch"},{0xA48,"task start user mode"},{0x3F50,"main task"},
    {0xB6A,"IRQ2 handler"},{0xBF4,"VBlank flag set"},{0xC66,"IRQ rte"},
};
static u8 milestone_seen[sizeof milestones / sizeof milestones[0]];

void tr_hook(u32 pc)
{
    insns_total++; insns_frame++;
    if (pc < 0x100000) pc_counts[pc]++;
    ring[ring_i++ & 63] = pc;
    if (pc < 0x100000 && !seen[pc]) {
        seen[pc] = 1; first_order[first_n++] = pc;
        for (unsigned i = 0; i < sizeof milestones / sizeof milestones[0]; i++)
            if (milestones[i].pc == pc && !milestone_seen[i]) {
                milestone_seen[i] = 1;
                printf("MILESTONE frame=%d insn=%llu pc=%06X %s\n", frame_no, insns_total, pc, milestones[i].name);
            }
    }
    if (pc == 0x9C6) scan_hits++;
    if (pc == 0xA06) dispatch_hits++;
    if (pc == 0xB6A) irq_hits++;
    if (pc == IDLE_PC_CANDIDATE) {
        idle_hits++;
#ifndef PNICK_IDLE_BUILD
        /* non-IDLE build: TR fires on flow fallthrough, exit frame here */
        resume_pc = IDLE_RESUME; longjmp(jb, RUN_IDLE);
#endif
        /* IDLE build: TR fires only on R_ resume after IRQ rte; let the
           E58 fill + rescan run, cpu_run() returns at flow L_ idle. */
    }
    if (insns_frame >= budget_frame) { resume_pc = pc; longjmp(jb, RUN_BUDGET); }
    if ((insns_total & 0xFFFFF) == 0) {
        struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
        double el = (now.tv_sec - t_start.tv_sec) + (now.tv_nsec - t_start.tv_nsec) / 1e9;
        if (el > wall_limit) { resume_pc = pc; longjmp(jb, RUN_WALL); }
    }
}
void cpu_bad(u32 pc) { bad_pc = pc; resume_pc = pc; longjmp(jb, RUN_BAD); }

static int run_once(void)
{
    insns_frame = 0;
    int r = setjmp(jb);
    if (r == 0) {
        cpu_run();  /* returns only if IDLE_PC build */
        resume_pc = C.pc;
        if (C.pc == IDLE_PC_CANDIDATE) { idle_hits++; return RUN_IDLE; }
        bad_pc = C.pc; return RUN_BAD;
    }
    C.pc = resume_pc;
    return r;
}

int main(int argc, char **argv)
{
    const char *prg_path = "../work/prg.bin";
    int frames = 600;
    const char *pcs_out = NULL, *gfx_out = NULL, *counts_out = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--budget") && i + 1 < argc) budget_frame = strtoull(argv[++i], 0, 0);
        else if (!strcmp(argv[i], "--coin") && i + 1 < argc) coin_frame = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--start") && i + 1 < argc) start_frame = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--play-from") && i + 1 < argc) play_from = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--pcs-out") && i + 1 < argc) pcs_out = argv[++i];
        else if (!strcmp(argv[i], "--gfx-out") && i + 1 < argc) gfx_out = argv[++i];
        else if (!strcmp(argv[i], "--counts-out") && i + 1 < argc) counts_out = argv[++i];
        else if (!strcmp(argv[i], "--wall") && i + 1 < argc) wall_limit = atof(argv[++i]);
        else prg_path = argv[i];
    }
    FILE *f = fopen(prg_path, "rb");
    if (!f) { perror(prg_path); return 2; }
    size_t got = fread(rom, 1, sizeof rom, f); fclose(f);
    printf("prg %s %zu bytes SSP=%08X reset=%08X\n", prg_path, got, host_rl(0), host_rl(4));
    memset(page80, 0xFF, sizeof page80);
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    memset(&C, 0, sizeof C);
    C.s = 1; C.ipl = 7; C.a[7] = host_rl(0); C.ssp = C.a[7]; C.pc = host_rl(4); C.irq = 0;

    int stops[5] = {0};
    frame_no = 0;
    int r = run_once();
    stops[r < 5 ? r : 0]++;
    printf("BOOT stop=%d frame_insns=%llu total=%llu unique_pcs=%d resume_pc=%06X ipl=%u s=%u\n",
           r, insns_frame, insns_total, first_n, resume_pc, C.ipl, C.s);
    if (r == RUN_BAD) printf("CPU_BAD pc=%06X\n", bad_pc);

    for (frame_no = 1; frame_no <= frames && r == RUN_IDLE; frame_no++) {
        C.irq = 2;
        r = run_once();
        stops[r < 5 ? r : 0]++;
        if (frame_no % 600 == 0 || r != RUN_IDLE) {
            printf("FRAME %d stop=%d frame_insns=%llu total=%llu unique_pcs=%d resume=%06X task_states=",
                   frame_no, r, insns_frame, insns_total, first_n, resume_pc);
            for (int t = 0; t < 16; t++) printf("%02X", wram[0x56 + t * 0x10]);
            printf(" flagFF0156=%02X snd181=%llu/%02X snd189=%llu/%02X mul=%llu\n",
                   wram[0x156], io_writes_181, snd_last_181, io_writes_189, snd_last_189, mul_reads);
        }
        if (r == RUN_BAD) {
            printf("CPU_BAD pc=%06X frame=%d last_pcs:", bad_pc, frame_no);
            for (int k = 0; k < 16; k++) printf(" %06X", ring[(ring_i - 16 + k) & 63]);
            printf("\n");
        }
        if (r == RUN_BUDGET || r == RUN_WALL) {
            printf("STOP %s at pc=%06X frame=%d last_pcs:", r == RUN_BUDGET ? "BUDGET" : "WALL", resume_pc, frame_no);
            for (int k = 0; k < 16; k++) printf(" %06X", ring[(ring_i - 16 + k) & 63]);
            printf("\n");
        }
    }
    struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
    double el = (now.tv_sec - t_start.tv_sec) + (now.tv_nsec - t_start.tv_nsec) / 1e9;
    printf("SUMMARY frames_run=%d stops idle=%d bad=%d budget=%d wall=%d insns=%llu unique_pcs=%d "
           "idle_hits=%llu scans=%llu dispatch=%llu irq=%llu wall_s=%.2f\n",
           frame_no - 1, stops[RUN_IDLE], stops[RUN_BAD], stops[RUN_BUDGET], stops[RUN_WALL],
           insns_total, first_n, idle_hits, scan_hits, dispatch_hits, irq_hits, el);
    printf("IO pages read:");  for (int p = 0; p < 256; p++) if (n_read[p]) printf(" %02X:%llu", p, n_read[p]);
    printf("\nIO pages write:"); for (int p = 0; p < 256; p++) if (n_write[p]) printf(" %02X:%llu", p, n_write[p]);
    printf("\nunmapped_count=%llu first:", unmapped_count);
    for (int i = 0; i < unmapped_n; i++) printf(" %06X", unmapped_first[i]);
    printf("\nCPSA shadow 800100:");
    for (int i = 0; i < 0x40; i += 2) printf(" %02X%02X", page80[0x100 + i], page80[0x101 + i]);
    printf("\nCPSB shadow 800140:");
    for (int i = 0; i < 0x40; i += 2) printf(" %02X%02X", page80[0x140 + i], page80[0x141 + i]);
    printf("\n");
    if (pcs_out) {
        FILE *o = fopen(pcs_out, "w");
        for (int i = 0; i < first_n; i++) fprintf(o, "%06x\n", first_order[i]);
        fclose(o);
        printf("pcs_out %s %d lines\n", pcs_out, first_n);
    }
    if (counts_out) {
        FILE *o = fopen(counts_out, "w");
        for (int i = 0; i < first_n; i++) fprintf(o, "%06x %llu\n", first_order[i], pc_counts[first_order[i]]);
        fclose(o); printf("counts_out %s %d lines\n", counts_out, first_n);
    }
    if (gfx_out) {
        FILE *o = fopen(gfx_out, "wb");
        fwrite(gfx, 1, sizeof gfx, o); fclose(o);
        /* also dump wram + page80 alongside for render/debug */
        char buf[1024]; snprintf(buf, sizeof buf, "%s.wram", gfx_out);
        o = fopen(buf, "wb"); fwrite(wram, 1, sizeof wram, o); fclose(o);
        snprintf(buf, sizeof buf, "%s.page80", gfx_out);
        o = fopen(buf, "wb"); fwrite(page80, 1, sizeof page80, o); fclose(o);
        printf("gfx_out %s %zu bytes (+.wram/.page80)\n", gfx_out, sizeof gfx);
    }
    return (stops[RUN_BAD] || stops[RUN_BUDGET] || stops[RUN_WALL]) ? 1 : 0;
}
