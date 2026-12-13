/* Pang!3 32X M3 (KotR M11C) — OKI MSM6295 voices on 32X PWM (master SH-2).
 * Drums arrive from the Z80 BGM player ring via MD -> COMM4;
 * SFX cmds are intercepted on the SH-2 latch queue (sfx_tab.h).
 * Mixing runs in the slave SH-2 PWM timer IRQ (TM=3 samples,
 * preempting the renderer; DMA/DREQ does not pace in MAME, see
 * pwm_oki.c). Master main loop only forwards COMM4 drum events. */
#ifndef P3_PWM_H
#define P3_PWM_H
#include "rt.h"

void pwm_init(void);            /* PWM regs, prime FIFO with center */
void pwm_irq(void);             /* slave PWM timer IRQ handler body */
void pwm_service(void);         /* master main loop: never returns */
/* producers (master vint context): queue only, applied by slave IRQ */
void pwm_queue_event(u8 phrase, u8 chanvol); /* phrase 0x80 = stop mask */
void pwm_queue_stop_all(void);  /* arcade cmd 0xF0 */

extern volatile u32 pwm_trig, pwm_busy_ignore, pwm_sfx, pwm_loop_retrig;
extern volatile u32 pwm_irqs, pwm_underrun, pwm_stop, pwm_q_drop;
extern volatile u32 pwm_voice_mask;
#endif
