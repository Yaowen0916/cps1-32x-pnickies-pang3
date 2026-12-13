/* Pang!3 (CPS-1 Mitchell 1995, 68000@12MHz) host harness for translated C.
 * Private research only; the reference ROM, assets not distributed.
 * Scheduler: scan 0x208E0 clr vblank-flag FF820E, 0x208EC SR=2600,
 * tst FF8B4C / FF8B53 / FF820E, task state>=4 -> 0x20964 dispatch
 * (16 tasks, stride 0x20, table FF8000), 0x20910 SR=2000 IRQ window.
 * Empty scan falls to IDLE_PC 0x2091C: if FF8B4C==0 && FF8B53!=0 &&
 * (s8)FF8B5A<=2 it does a catch-up timer tick (state1 tasks decrement,
 * FF8B5A++ capped by the <=2 test; IRQ resets FF8B5A and normally ticks
 * itself at 0x20B80). Yielding at 0x2091C is therefore only spin-equivalent
 * when the tick condition is FALSE; when true the harness immediately
 * re-runs cpu_run() without IRQ so the R_ resume executes the tick.
 * IRQ2 handler 0x20AE2: CPS regs from WRAM shadows, sound queue drain
 * 0x230CE (latches 0x800189/0x800181), input decode 0x20C4C/0x20C86.
 * EEPROM 93C46 at 0x80017A: write bit7=CS bit6=CLK bit0=DI, read bit0=DO
 * (routines 0x238DE read / 0x23936 erase+write / 0x23AAE send 10-bit cmd /
 * 0x23ADE clock pulse / 0x239F6 wait-ready poll DO==1).
 * Inputs (MAME ioport probe, active-low): 0x800001=P1 0x800000=P2,
 * R=01 L=02 D=04 U=08 Shot=10; 0x800018 coin1=01 coin2=02 service1=04
 * start1=10 start2=20 service-mode=40; DIP 0x80001A/1C/1E = FF (unused).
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

/* ---- EEPROM 93C46 (64x16 Microwire) ---- */
static u16 eeprom[64];
static int ee_cs, ee_clk, ee_di, ee_do = 1, ee_we;
static int ee_bits;               /* bits shifted in current instruction */
static u32 ee_shift;              /* instruction + write data shift reg */
static int ee_mode;               /* 0 idle/instr, 1 read-out, 2 write-data */
static int ee_addr;               /* latched at instruction decode (game clocks
                                     once more after ERASE cmd before CS low) */
static u16 ee_out; static int ee_out_bits, ee_dummy;
static unsigned long long ee_reads, ee_writes, ee_erases, ee_ewen, ee_ewds, ee_polls;
static int ee_trace; static int ee_trace_n;
#define EE_TRACE(...) do { if (ee_trace && ee_trace_n < 40) { ee_trace_n++; printf(__VA_ARGS__); } } while (0)
static void ee_write(u16 v)
{
    int cs = (v >> 7) & 1, clk = (v >> 6) & 1; ee_di = v & 1;
    if (cs && !ee_cs) { ee_bits = 0; ee_shift = 0; ee_mode = 0; ee_do = 1; }
    if (!cs && ee_cs) {           /* CS falling: commit erase/write */
        if (ee_mode == 2 || ee_mode == 3)
            EE_TRACE("EE cs-fall mode=%d bits=%d shift=%07X we=%d\n", ee_mode, ee_bits, ee_shift, ee_we);
        if (ee_mode == 2 && ee_bits >= 26 && ee_we) {
            eeprom[ee_addr] = ee_shift & 0xFFFF; ee_writes++;
        } else if (ee_mode == 3 && ee_we) {
            eeprom[ee_addr] = 0xFFFF; ee_erases++;
        }
        ee_mode = 0; ee_do = 1;
    }
    if (cs && clk && !ee_clk) {   /* CLK rising */
        if (ee_mode == 1) {       /* read-out: advance DO */
            if (ee_out_bits > 0) { ee_do = (ee_out >> 15) & 1; ee_out <<= 1; ee_out_bits--; }
            else ee_do = 1;
        } else {
            ee_shift = (ee_shift << 1) | ee_di; ee_bits++;
            if (ee_bits == 10) {  /* instruction complete: 1 op1 op0 addr6 */
                if (((ee_shift >> 6) & 3) != 2)
                    EE_TRACE("EE instr %03X op=%d addr=%d\n", ee_shift & 0x3FF, (ee_shift >> 6) & 3, ee_shift & 0x3F);
                int op = (ee_shift >> 6) & 3, addr = ee_shift & 0x3F; ee_addr = addr;
                if (op == 2) {    /* READ: 16 samples, MSB first.
                                     dummy=1: samples are 0,D15..D1 (word>>1) */
                    ee_mode = 1; ee_reads++;
                    ee_out = ee_dummy ? (u16)(eeprom[addr] >> 1) : eeprom[addr];
                    ee_out_bits = 16;
                } else if (op == 1) ee_mode = 2;       /* WRITE: 16 data bits follow */
                else if (op == 3) ee_mode = 3;         /* ERASE */
                else {            /* op 0: EWDS/WRAL/ERAL/EWEN by addr[5:4] */
                    if ((addr >> 4) == 3) { ee_we = 1; ee_ewen++; }
                    else if ((addr >> 4) == 0) { ee_we = 0; ee_ewds++; }
                    ee_mode = 4;
                }
            }
        }
    }
    ee_cs = cs; ee_clk = clk;
}
static u16 ee_read(void) { ee_polls++; return ee_do & 1; }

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
/* Bot: replicates mame/coverage.lua gameplay scenario exactly.
 * Lua sets inputs at frame_done(F) for frame F+1; harness input_byte is
 * sampled by the IRQ at the start of frame_no, so evaluate bot(frame_no-1)
 * via bot_frame below. */
static int frame_no;
static int scenario;              /* 0 attract, 1 gameplay, 2 gameplay2p */
static int rpulse(int f, int first, int period, int width)
{ return f >= first && ((f - first) % period) < width; }
static u8 input_byte(u32 a)
{
    u8 v = 0xFF;
    if (!scenario) return v;
    int f = frame_no - 1; if (f < 0) f = 0;
    int coin1=0,coin2=0,start1=0,start2=0,p1l=0,p1r=0,p1shot=0,p1up=0,p2l=0,p2r=0,p2shot=0;
    if (rpulse(f,420,180,10) && f < 2400) { coin1=1; if (scenario==2) coin2=1; }
    if (rpulse(f,540,180,10) && f < 2400) { start1=1; if (scenario==2) start2=1; }
    if (f >= 900) {
        int g = f - 900, ph = (g/70) % 4;
        if (ph==0) p1l=1; else if (ph==2) p1r=1;
        if (g%50 < 8) p1shot=1;
        if (g%130 == 65) p1up=1;
        if (scenario==2) { if (ph==1) p2r=1; else if (ph==3) p2l=1; if (g%55<8) p2shot=1; }
        if (g%3600 == 1800) coin1=1;
        if (g%3600 == 1920) start1=1;
    }
    if (a == 0x800018) {
        if (coin1) v &= ~0x01; if (coin2) v &= ~0x02;
        if (start1) v &= ~0x10; if (start2) v &= ~0x20;
    } else if (a == 0x800001) {   /* P1 */
        if (p1r) v &= ~0x01; if (p1l) v &= ~0x02;
        if (p1up) v &= ~0x08; if (p1shot) v &= ~0x10;
    } else if (a == 0x800000) {   /* P2 */
        if (p2r) v &= ~0x01; if (p2l) v &= ~0x02; if (p2shot) v &= ~0x10;
    }
    return v;
}
u8 host_rb(u32 a)
{
    a &= 0xFFFFFF; n_read[a >> 16]++;
    if (a >= 0x800000 && a < 0x800020) return input_byte(a);
    if (a == 0x80017A) return (u8)(ee_read() >> 8);
    if (a == 0x80017B) return (u8)ee_read();
    if (a == 0x800142) { mul_reads++; return (u8)(((cpsb_146 * cpsb_144) & 0xFFFF) >> 8); }
    if (a == 0x800143) { mul_reads++; return (u8)((cpsb_146 * cpsb_144) & 0xFF); }
    u8 *p = backing(a, 0);
    if (!p) { note_unmapped(a); return 0xFF; }
    return *p;
}
u16 host_rw(u32 a)
{
    if ((a & 0xFFFFFF) == 0x80017A) { n_read[0x80]++; return ee_read(); }
    return (host_rb(a) << 8) | host_rb(a + 1);
}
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
    if (a == 0x80017A) { n_write[0x80]++; ee_write(v); page80[0x17A]=v>>8; page80[0x17B]=v; return; }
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

#define IDLE_PC 0x2091C
static jmp_buf jb;
enum { RUN_IDLE = 1, RUN_BAD, RUN_BUDGET, RUN_WALL };
static u32 bad_pc, resume_pc;
static unsigned long long insns_total, insns_frame, budget_frame = 8000000ULL;
static unsigned long long idle_returns, catchup_runs, scan_hits, dispatch_hits, irq_hits;
static u8 seen[0x100000];
static unsigned long long pc_counts[0x100000];
static u32 first_order[0x100000]; static int first_n;
static u32 ring[64]; static int ring_i;
static struct timespec t_start; static double wall_limit = 120.0;
static const struct { u32 pc; const char *name; } milestones[] = {
    {0x624,"reset"},{0x208E0,"scheduler scan"},{0x20964,"task dispatch"},
    {0x20AE2,"IRQ2 handler"},{0x238DE,"EEPROM read-all"},{0x23936,"EEPROM write-all"},
    {0x23AF4,"EEPROM verify"},{0x20C86,"input IN1 read"},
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
    if (pc == 0x208E0) scan_hits++;
    if (pc == 0x20964) dispatch_hits++;
    if (pc == 0x20AE2) irq_hits++;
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
        cpu_run();  /* returns only at IDLE_PC flow entry */
        resume_pc = C.pc;
        if (C.pc == IDLE_PC) { idle_returns++; return RUN_IDLE; }
        bad_pc = C.pc; return RUN_BAD;
    }
    C.pc = resume_pc;
    return r;
}
static int tick_condition(void)
{   /* 0x2091C: tst FF8B4C / bne rescan; tst FF8B53 / beq rescan;
       cmpi #2,FF8B5A / bgt rescan; else catch-up tick */
    return wram[0x8B4C] == 0 && wram[0x8B53] != 0 && (s8)wram[0x8B5A] <= 2;
}
static void dump_state(const char *prefix)
{
    char buf[1024]; FILE *o;
    snprintf(buf, sizeof buf, "%s.gfxram", prefix); o = fopen(buf, "wb");
    fwrite(gfx, 1, sizeof gfx, o); fclose(o);
    snprintf(buf, sizeof buf, "%s.wram", prefix); o = fopen(buf, "wb");
    fwrite(wram, 1, sizeof wram, o); fclose(o);
    snprintf(buf, sizeof buf, "%s.page80", prefix); o = fopen(buf, "wb");
    fwrite(page80, 1, sizeof page80, o); fclose(o);
    printf("dump %s frame=%d\n", prefix, frame_no);
}

int main(int argc, char **argv)
{
    const char *prg_path = "../work/prg.bin";
    const char *ee_path = "../mame/runtime/nvram/pang3/eeprom";
    const char *pcs_out = NULL, *gfx_out = NULL, *counts_out = NULL, *ee_out = NULL;
    const char *dump_prefix = NULL;
    int frames = 600; int dump_at[32]; int n_dump = 0;
    for (int i = 0; i < 64; i++) eeprom[i] = 0xFFFF;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i+1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--budget") && i+1 < argc) budget_frame = strtoull(argv[++i],0,0);
        else if (!strcmp(argv[i], "--scenario") && i+1 < argc) {
            const char *s = argv[++i];
            scenario = !strcmp(s,"gameplay") ? 1 : !strcmp(s,"gameplay2p") ? 2 : 0;
        }
        else if (!strcmp(argv[i], "--pcs-out") && i+1 < argc) pcs_out = argv[++i];
        else if (!strcmp(argv[i], "--gfx-out") && i+1 < argc) gfx_out = argv[++i];
        else if (!strcmp(argv[i], "--counts-out") && i+1 < argc) counts_out = argv[++i];
        else if (!strcmp(argv[i], "--eeprom") && i+1 < argc) ee_path = argv[++i];
        else if (!strcmp(argv[i], "--eeprom-out") && i+1 < argc) ee_out = argv[++i];
        else if (!strcmp(argv[i], "--eeprom-dummy") && i+1 < argc) ee_dummy = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ee-trace")) ee_trace = 1;
        else if (!strcmp(argv[i], "--dump-prefix") && i+1 < argc) dump_prefix = argv[++i];
        else if (!strcmp(argv[i], "--dump-at") && i+1 < argc) {
            char *s = argv[++i], *tok = strtok(s, ",");
            while (tok && n_dump < 32) { dump_at[n_dump++] = atoi(tok); tok = strtok(NULL, ","); }
        }
        else if (!strcmp(argv[i], "--wall") && i+1 < argc) wall_limit = atof(argv[++i]);
        else prg_path = argv[i];
    }
    FILE *f = fopen(prg_path, "rb");
    if (!f) { perror(prg_path); return 2; }
    size_t got = fread(rom, 1, sizeof rom, f); fclose(f);
    printf("prg %s %zu bytes SSP=%08X reset=%08X scenario=%d\n",
           prg_path, got, host_rl(0), host_rl(4), scenario);
    if (ee_path && strcmp(ee_path, "none")) {
        f = fopen(ee_path, "rb");
        if (f) {
            u8 raw[128]; size_t n = fread(raw, 1, 128, f); fclose(f);
            for (int i = 0; i < 64 && 2*i+1 < (int)n; i++)
                eeprom[i] = raw[2*i] | (raw[2*i+1] << 8);   /* MAME nvram: LE words */
            printf("eeprom loaded %s %zu bytes dummy=%d\n", ee_path, n, ee_dummy);
        } else printf("eeprom %s not found, all FFFF\n", ee_path);
    } else printf("eeprom none, all FFFF dummy=%d\n", ee_dummy);
    memset(page80, 0xFF, sizeof page80);
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    memset(&C, 0, sizeof C);
    C.s = 1; C.ipl = 7; C.a[7] = host_rl(0); C.ssp = C.a[7]; C.pc = host_rl(4); C.irq = 0;

    int stops[5] = {0};
    frame_no = 0;
    int r = run_once();
    stops[r < 5 ? r : 0]++;
    printf("BOOT stop=%d frame_insns=%llu total=%llu unique_pcs=%d resume_pc=%06X ipl=%u s=%u tickcond=%d\n",
           r, insns_frame, insns_total, first_n, resume_pc, C.ipl, C.s, tick_condition());
    if (r == RUN_BAD) printf("CPU_BAD pc=%06X\n", bad_pc);
    /* boot catch-up ticks, if any, before first IRQ */
    for (int k = 0; r == RUN_IDLE && tick_condition() && k < 8; k++) {
        catchup_runs++; r = run_once(); stops[r < 5 ? r : 0]++;
    }

    for (frame_no = 1; frame_no <= frames && r == RUN_IDLE; frame_no++) {
        C.irq = 2;
        r = run_once();
        stops[r < 5 ? r : 0]++;
        for (int k = 0; r == RUN_IDLE && tick_condition() && k < 8; k++) {
            catchup_runs++; r = run_once(); stops[r < 5 ? r : 0]++;
            if (k == 7 && tick_condition())
                printf("WARN catchup cap frame=%d b5a=%02X\n", frame_no, wram[0x8B5A]);
        }
        if (dump_prefix) for (int d = 0; d < n_dump; d++) if (dump_at[d] == frame_no) {
            char buf[1024]; snprintf(buf, sizeof buf, "%s_%d", dump_prefix, frame_no);
            dump_state(buf);
        }
        if (frame_no % 600 == 0 || r != RUN_IDLE) {
            printf("FRAME %d stop=%d frame_insns=%llu total=%llu unique_pcs=%d resume=%06X task_states=",
                   frame_no, r, insns_frame, insns_total, first_n, resume_pc);
            for (int t = 0; t < 16; t++) printf("%04X ", (wram[0x8000+t*0x20]<<8)|wram[0x8001+t*0x20]);
            printf("b4c=%02X b53=%02X b5a=%02X snd181=%llu/%02X snd189=%llu/%02X mul=%llu ee_r=%llu ee_w=%llu\n",
                   wram[0x8B4C], wram[0x8B53], wram[0x8B5A],
                   io_writes_181, snd_last_181, io_writes_189, snd_last_189, mul_reads,
                   ee_reads, ee_writes);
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
           "idle_returns=%llu catchup=%llu scans=%llu dispatch=%llu irq=%llu wall_s=%.2f\n",
           frame_no - 1, stops[RUN_IDLE], stops[RUN_BAD], stops[RUN_BUDGET], stops[RUN_WALL],
           insns_total, first_n, idle_returns, catchup_runs, scan_hits, dispatch_hits, irq_hits, el);
    printf("EEPROM reads=%llu writes=%llu erases=%llu ewen=%llu ewds=%llu polls=%llu we=%d\n",
           ee_reads, ee_writes, ee_erases, ee_ewen, ee_ewds, ee_polls, ee_we);
    printf("IO pages read:");  for (int p = 0; p < 256; p++) if (n_read[p]) printf(" %02X:%llu", p, n_read[p]);
    printf("\nIO pages write:"); for (int p = 0; p < 256; p++) if (n_write[p]) printf(" %02X:%llu", p, n_write[p]);
    printf("\nunmapped_count=%llu first:", unmapped_count);
    for (int i = 0; i < unmapped_n; i++) printf(" %06X", unmapped_first[i]);
    printf("\nCPSA shadow 800100:");
    for (int i = 0; i < 0x40; i += 2) printf(" %02X%02X", page80[0x100+i], page80[0x101+i]);
    printf("\nCPSB shadow 800140:");
    for (int i = 0; i < 0x40; i += 2) printf(" %02X%02X", page80[0x140+i], page80[0x141+i]);
    printf("\n");
    if (pcs_out) {
        FILE *o = fopen(pcs_out, "w");
        for (int i = 0; i < first_n; i++) fprintf(o, "%06x\n", first_order[i]);
        fclose(o); printf("pcs_out %s %d lines\n", pcs_out, first_n);
    }
    if (counts_out) {
        FILE *o = fopen(counts_out, "w");
        for (int i = 0; i < first_n; i++) fprintf(o, "%06x %llu\n", first_order[i], pc_counts[first_order[i]]);
        fclose(o); printf("counts_out %s %d lines\n", counts_out, first_n);
    }
    if (gfx_out) dump_state(gfx_out);
    if (ee_out) {
        FILE *o = fopen(ee_out, "wb");
        for (int i = 0; i < 64; i++) { fputc(eeprom[i] & 0xFF, o); fputc(eeprom[i] >> 8, o); }
        fclose(o); printf("eeprom_out %s\n", ee_out);
    }
    return (stops[RUN_BAD] || stops[RUN_BUDGET] || stops[RUN_WALL]) ? 1 : 0;
}
