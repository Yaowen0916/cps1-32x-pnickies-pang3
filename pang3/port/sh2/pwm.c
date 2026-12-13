/* Pang!3 32X M3 — OKI PWM mixer (KotR M11C, gain -2.5dB start). See pwm.h.
 *
 * Gain staging (conservative, M10 BGM level, so
 * the FM side is untouched and PWM is matched to it): in the arcade
 * reference mix (sndref, cmd01) OKI drums dominate energy
 * (RMS 2801 vs 8ch FM 490 at gains OKI 0.9 / FM 0.35; 6ch FM with
 * the M7 gain 0.493 is ~598, ratio 4.7x). MAME M10 BGM-only RMS was
 * ~246, so drums should land near RMS 1150 in the same WAV scale.
 * Mixer sum = sum(sig * okivol[vol]) with sig +-2048; the reference
 * WAV value is sum/2*0.9 (cmd01 drum sum RMS 6224, peak 36600).
 * MAME PWM DAC slope measured 6.4 WAV units per pulse unit (center
 * 522 -> DC -9640, pulse 0 -> -12980). Gain 1/32 measured gameplay
 * RMS 1506 / peak 4548 (drums+SFX+FM, no clipping) vs arcade-ratio
 * target ~1175, so final gain is 3/128 (~-2.5 dB, conservative)
 * with soft-knee transient compression above dev 384.
 * Real-hardware DAC/FM balance unverified. */
#include "pwm.h"
#include "mars.h"

#define PWM_CTRL   (*(volatile u16 *)0x20004030)
#define PWM_CYCLE  (*(volatile u16 *)0x20004032)
#define PWM_MONO   (*(volatile u16 *)0x20004038)
/* Feeding: slave SH-2 PWM timer IRQ every TM=3 samples fills the
 * FIFO (preempts the renderer; master logic/vint never blocks it).
 * DMA/DREQ (Doom 32X scheme, CHCR 0x18E5) was tried first: in MAME
 * 0.264 the SH-2 DMA ignores DREQ pacing and transfers instantly
 * (measured 8374 buffers/12 s vs 688 expected, samples dropped at
 * the 1-deep FIFO), so it cannot produce MAME evidence; IRQ feeding
 * is the documented alternative. TM=4 balances IRQ cost against
 * FIFO depth (TM=3 cost the slave renderer ~22% in MAME; real-HW
 * FIFO depth vs TM still to verify on hardware). */

#define CYCLE      1045            /* NTSC 23.011MHz/1045 = 22.0 kHz */
#define CENTER     522
#define IRQ_SAMPLES 3              /* TM=3: IRQ every 3 samples (M4: was 4;
                                      FIFO ran empty at IRQ entry, PicoDrive
                                      jitter -> audible lag/gaps) */
#define PHASE_INC  22545u          /* 7576/22025 in 16.16 */
/* dev = sum * 3/128: arcade drum ratio minus ~2.5 dB (conservative) */
#define OKI_BASE   ((const u8 *)0x02220000u)  /* cart 0x220000, fixed slot */
#define HIST       ((volatile u16 *)0x2603F800u)  /* 128 x u16 cmd hist */

volatile u32 pwm_trig, pwm_busy_ignore, pwm_sfx, pwm_loop_retrig;
volatile u32 pwm_irqs, pwm_underrun, pwm_stop, pwm_q_drop;
volatile u32 pwm_voice_mask;

static const s16 steps[49] = {16,17,19,21,23,25,28,31,34,37,41,45,50,55,
    60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,
    337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,
    1552};
static const s8 idxadj[8] = {-1,-1,-1,-1,2,4,6,8};
static const u8 okivol[16] = {0x20,0x16,0x10,0x0B,0x08,0x06,0x04,0x03,
                              0x02,0,0,0,0,0,0,0};

typedef struct {
    const u8 *p, *end;
    s16 sig, cur, next;
    u8 step, nib, vol, on;
    u32 phase;
} Voice;
static Voice v[4];
static u32 active_mask;

/* pending events: vint SFX queue + MD drum events via COMM4.
 * Encoding u16: phrase | chanvol<<8; phrase 0x80 = stop (chanvol =
 * stop mask, bits 3-6); phrase 0xFF = stop all + cancel loops. */
/* queues in SDRAM spare via cache-through alias: master produces,
 * slave consumes, neither may see a stale cached copy */
#define ev_q      ((volatile u16 *)0x2603F100u)  /* SFX: master vint */
#define drum_q    ((volatile u16 *)0x2603F180u)  /* drums: master main */
#define ev_head   (*(volatile u8 *)0x2603F200u)
#define ev_tail   (*(volatile u8 *)0x2603F201u)
#define drum_head (*(volatile u8 *)0x2603F202u)
#define drum_tail (*(volatile u8 *)0x2603F203u)
/* counters: slave writes through cache-through so probes see them */
#define CINC(x) (*(volatile u32 *)((u32)&(x) | 0x20000000u))++
static void ev_push(u16 e)
{
    u8 nh = (u8)((ev_head + 1) & 63);
    if (nh == ev_tail) { CINC(pwm_q_drop); return; }
    ev_q[ev_head] = e;
    ev_head = nh;
}
static void drum_push(u16 e)
{
    u8 nh = (u8)((drum_head + 1) & 63);
    if (nh == drum_tail) { CINC(pwm_q_drop); return; }
    drum_q[drum_head] = e;
    drum_head = nh;
}

void pwm_queue_event(u8 phrase, u8 chanvol)
{
    CINC(pwm_sfx);
    ev_push((u16)(phrase | (chanvol << 8)));
}
void pwm_queue_stop_all(void) { ev_push(0xFF00); }

/* loop retrigger state (slave IRQ context only) */
static u8 loop_cmd;
static u32 sample_count, loop_next_sample;

static s16 decode_next(Voice *w)
{
    if (!w->on) return 0;
    u8 b = *w->p;
    int n = w->nib ? (b & 15) : (b >> 4);
    int diff = ((2 * (n & 7) + 1) * steps[w->step]) >> 3;
    if (n & 8) diff = -diff;
    int sig = w->sig + diff;
    if (sig > 2047) sig = 2047;
    if (sig < -2048) sig = -2048;
    w->sig = (s16)sig;
    int st = w->step + idxadj[n & 7];
    w->step = (u8)(st < 0 ? 0 : st > 48 ? 48 : st);
    if (w->nib) {
        w->p++;
        if (w->p > w->end) w->on = 0;
    }
    w->nib ^= 1;
    return w->sig;
}

static void trigger(u8 phrase, u8 chanvol)
{
    const u8 *e = OKI_BASE + (phrase << 3);
    /* pack is 306014B > 256KB: appended phrases 84-101 have 24-bit
     * addresses >= 0x40000, do NOT mask to 18 bits (SOUND.md S3) */
    u32 s = ((u32)e[0] << 16) | ((u32)e[1] << 8) | e[2];
    u32 t = ((u32)e[3] << 16) | ((u32)e[4] << 8) | e[5];
    if (s >= t) return;
    int force = e[6];                   /* YM SFX phrases 84-101 */
    for (int i = 0; i < 4; i++) {
        if (!(chanvol & (0x10 << i))) continue;
        Voice *w = &v[i];
        if (w->on && !force) {          /* MSM6295 busy-ignore */
            CINC(pwm_busy_ignore);
            continue;
        }
        w->on = 0;
        w->p = OKI_BASE + s;
        w->end = OKI_BASE + t;
        w->nib = 0; w->sig = 0; w->step = 0;
        w->vol = okivol[chanvol & 15];
        w->cur = 0;
        w->on = 1;
        w->next = decode_next(w);
        w->phase = 0;
        active_mask |= 1u << i;
        CINC(pwm_trig);
    }
}

static void apply_event(u16 e)
{
    u8 phrase = (u8)e, chanvol = (u8)(e >> 8);
    if (phrase == 0xFF) {               /* stop all */
        for (int i = 0; i < 4; i++) v[i].on = 0;
        loop_cmd = 0;
        CINC(pwm_stop);
    } else if (phrase == 0xFE) {        /* unused in pnickies */
    } else if (phrase == 0x80) {        /* stop mask bits 3-6 */
        for (int i = 0; i < 4; i++)
            if (chanvol & (8 << i)) v[i].on = 0;
        CINC(pwm_stop);
    } else {
        trigger(phrase, chanvol);
    }
}

/* MD drum event on COMM4: 0x8000 | phrase<<7 | chanmask<<3 | vol
 * (vol capped at 7; stop: phrase 0x7F, chanmask = stop voices).
 * MD waits for COMM4 == 0 (ack) before sending the next. */
static void poll_comm4(void)
{
    u16 c = MARS_SYS_COMM4;
    if (!(c & 0x8000)) return;
    MARS_SYS_COMM4 = 0;
    u8 phrase = (u8)((c >> 7) & 0x7F);
    u8 chanmask = (u8)((c >> 3) & 0xF);
    u8 vol = (u8)(c & 7);
    if (phrase == 0x7F) {
        drum_push((u16)(0x80 | ((chanmask << 3) << 8)));
    } else {
        drum_push((u16)(phrase | (((chanmask << 4) | vol) << 8)));
    }
}

static u16 render_sample(void)
{
    int sum = 0;
    for (int i = 0; i < 4; i++) {
        if (!(active_mask & (1u << i))) continue;
        Voice *w = &v[i];
        w->phase += PHASE_INC;
        while (w->phase >= 65536u) {
            w->phase -= 65536u;
            w->cur = w->next;
            w->next = decode_next(w);
        }
        int s = w->cur + (((w->next - w->cur) * (int)(w->phase >> 8)) >> 8);
        sum += s * w->vol;
    }
    int dev = (sum * 3) >> 7;
    /* soft knee: drum/SFX transients compress instead of hard-clip
     * at the pulse-width limit (arcade OKI peaks clip similarly) */
    if (dev > 384) dev = 384 + ((dev - 384) >> 2);
    if (dev < -384) dev = -384 + ((dev + 384) >> 2);
    if (dev > CENTER - 8) dev = CENTER - 8;
    if (dev < -(CENTER - 8)) dev = -(CENTER - 8);
    return (u16)(CENTER + dev);
}

void pwm_init(void)
{
    for (int i = 0; i < 128; i++) HIST[i] = 0;
    ev_head = ev_tail = drum_head = drum_tail = 0;
    PWM_CYCLE = CYCLE;
    PWM_CTRL = 0x0385;                  /* TM=3, RTP=1, L/R mode 01 */
    for (int i = 0; i < IRQ_SAMPLES; i++) PWM_MONO = CENTER;
}

/* slave PWM timer IRQ: drain queues, retrigger loops, fill FIFO */
void pwm_irq(void)
{
    CINC(pwm_irqs);
    if (PWM_MONO & 0x4000) CINC(pwm_underrun);   /* FIFO empty at entry */
    /* Fill FIFO FIRST (top up while !FULL, cap IRQ_SAMPLES+1): queue
     * draining/trigger cart reads must not delay the first sample
     * after an empty FIFO. New voices start next IRQ (<=3 samples). */
    for (int i = 0; i < IRQ_SAMPLES + 1; i++) {
        if (i >= IRQ_SAMPLES && (PWM_MONO & 0x8000)) break;
        PWM_MONO = render_sample();
        sample_count++;
    }
    while (ev_tail != ev_head) {
        u16 e = ev_q[ev_tail];
        ev_tail = (u8)((ev_tail + 1) & 63);
        apply_event(e);
    }
    while (drum_tail != drum_head) {
        u16 e = drum_q[drum_tail];
        drum_tail = (u8)((drum_tail + 1) & 63);
        apply_event(e);
    }
    u32 mask = 0;
    for (int i = 0; i < 4; i++) if (v[i].on || v[i].next) mask |= 1u << i;
    active_mask = mask;
    *(volatile u32 *)((u32)&pwm_voice_mask | 0x20000000u) = mask;
}

/* master main loop: forward MD drum events (COMM4) to the queue */
void pwm_service(void)
{
    for (;;) {
        poll_comm4();
        for (volatile int i = 0; i < 200; i++) ;
    }
}
