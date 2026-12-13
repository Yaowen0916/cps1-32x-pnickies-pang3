/* Pnickies 32X M3 (KotR M11C) — OKI MSM6295 voices on 32X PWM (master SH-2).
 * Drums arrive from the Z80 BGM player ring via MD -> COMM4;
 * SFX cmds are intercepted on the SH-2 latch queue (sfx_tab.h).
 * Mixing runs in the slave SH-2 PWM timer IRQ (TM=3 samples,
 * preempting the renderer; DMA/DREQ does not pace in MAME, see
 * pwm_oki.c). Master main loop only forwards COMM4 drum events. */
#ifndef PN_PWM_H
#define PN_PWM_H
#include "rt.h"

void pwm_init(void);            /* PWM regs, prime FIFO with center */
void pwm_irq(void);             /* slave PWM timer IRQ handler body */
void pwm_service(void);         /* master main loop: never returns */
/* producers (master vint context): queue only, applied by pwm_service */
void pwm_queue_sfx(u8 cmd);     /* arcade SFX cmd 0x04-0x17/0x50-0x67 */
void pwm_queue_stop_all(void);  /* arcade cmd 0xF0 */

extern volatile u32 pwm_trig, pwm_busy_ignore, pwm_sfx, pwm_loop_retrig;
extern volatile u32 pwm_irqs, pwm_underrun, pwm_stop, pwm_q_drop;
extern volatile u32 pwm_voice_mask;
#endif
