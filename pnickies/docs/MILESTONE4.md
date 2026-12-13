# PNICKJ 32X — Milestone 4: vertical lines + sound lag fix

Date: 2026-12-13 (Taipei). The generated ROM contains game assets and must NOT be distributed. Trigger: PicoDrive retest of
M3 — strange vertical lines, slight sound lag.

## Vertical lines — root cause proven
Dirty-cell clear in `draw_cell` word-cleared from `clip_x0`; with the
384→320 squeeze, clip_x0 is odd for cells cx=2,5,8,11,14..., so the
clear also zeroed dx=clip_x0-1, which the clipped blit never
redraws. Result: full-height black columns at dx=26,66,106,146,...
(every 40 dest px) — exactly the reported screenshot spacing, and MAME
M3 snap_final_play/0003 measured those columns 224/224 black.
Fix: byte-safe clear preserving neighbour bytes at odd start/end.
M4 MAME snapshots: max dark column 45/224 (normal artwork), lines gone.

## Sound lag mitigations
- PWM TM 4→3 samples/IRQ; FIFO fill-first in IRQ (queue drain and
  trigger cart reads no longer delay first sample after empty FIFO),
  top-up while !FULL. MAME underrun-at-entry 100%→90% of IRQs.
- BGM/stop commands: one-per-vint → bounded MD-ack spin, all queued
  cmds go out same vint (stop+BGM pair no longer +16ms/cmd).
- MD OKI drum drain poll 2.5ms→1.25ms.
- Renderer: active-obj list built once per packet (draw_cell no
  longer scans 256 objs × ~197 dirty cells); offsets TM=3 IRQ cost.
  Render total by f1800: 277→363; gameplay interval still ~28
  renders/600 logic frames in MAME (~2.8fps display, logic 60fps).

## Verification (MAME 32X, BOT=play, 2400f)
- dbg_bad=0, gfx_bad=0, logic lframes=1703 @f1800 (same as M3),
  slots 166, overflow 0, pwm_trig=121, SFX/BGM present.
- WAV last-10s AC RMS 832 vs M3 853, peak similar — no level change.
- ROM `work/pnickj32x_m4.32x` 4MB, SHA-1
  a4a4bc0f4e27d6f317206585575a4c8948b04e91, verify ALL PASS.
  M3 ROM retained unchanged (cd9f091c...).
- PicoDrive retest pending: lines expected gone; sound lag
  improvement is mitigations, not yet proven on PicoDrive.
