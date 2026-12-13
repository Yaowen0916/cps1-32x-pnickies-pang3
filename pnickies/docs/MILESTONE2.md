# PNICKJ 32X — Milestone 2: MAME trace coverage + idle PC + host harness boot

Date: 2026-12-13 (Taipei). ROM: the reference `pnickj.zip`
(SHA-1 `6942354c3a8fc95f7dab3ee447fa379c65c5aabc`, unmodified, private research
only, not distributed). Pipeline: KotR M2/M5 method. MAME 0.264
(`/usr/games/mame`).

## Verdict

**Coverage closed far enough to boot and run attract on host.**
Merged MAME coverage **6,838 unique PCs** (attract 150 s + 1P gameplay 150 s +
2P gameplay 120 s); **IDLE_PC = 0x9F2** identified and enabled in the
translator; host harness boots from reset and runs **9,000 frames (~150 s)
of attract in ~1 s wall**, reproducing **4,987 / 4,988 (99.98%)** of the MAME
attract PC set, zero `cpu_bad`, zero unmapped accesses. Translator re-run:
**11,957 insns / 3,741 labels / 3,525 dispatch, OVERLAP 0**, gcc syntax 0
errors. Not yet playable on 32X: no gfx rendering, no sound, input mapping
only partly verified (see gaps).

## 1. MAME setup

- `mame/roms/pnickj.zip` is a byte copy of the reference file (SHA-1 identical).
- Missing PLD `ioc1.ic7` (260 B): zero placeholder at
  `mame/roms_extra/pnickj/ioc1.ic7` on a second rompath, same as KotR.
  MAME warns `WRONG CHECKSUMS` but runs; PLD is not simulated.
  `pkb10b.1a` is `NO GOOD DUMP KNOWN` in MAME, not required.
- Driver: `mame/run_mame.sh` (Xvfb, rompaths, snapshot/runtime dirs) +
  `mame/coverage.lua` (ioport-field input pulses, KotR M3-proven API;
  fields dumped to log: Coin 1/2, 1/2P Start, P1/P2 L/R/U/D + Button 1–3).
- Probes with screenshots first (90 s each, snapshot every 600 frames):
  attract = title at ~10 s, then a long how-to-play demo (still running at
  80 s); gameplay input (coin/start pulses from frame 420/540, menu sweep,
  then L/R/down + rotate pattern) reaches the title menu
  （ひとりであそぶ / ふたりでたいせん) by 10 s, in-game by 20 s, score 300 by
  ~70 s, stack growing. Contact sheets:
  `mame/snapshots/m2_attract_probe_contact.png`,
  `mame/snapshots/m2_gameplay_probe_contact.png` (private, not distributed).

**384→320 warning (corrects M1 optimism):** in gameplay the two playfields
sit at the far left and far right edges of the 384-wide screen with the
score/NEXT column in the middle. A naive 320 crop cuts both playfields.
32X needs a layout decision (scale, reposition, or 320-wide re-layout of
the CPS-B layers), not a crop. This is now a known M3+ design item.

## 2. Trace method: loop-condensed, streamed

KotR used `trace …,noloop`. Here a 5 s noloop smoke took 140 s wall
(4.85% speed, 5,427,677 insns — the scheduler spin dominates), so a 150 s
noloop trace would take ~1 hour each. Instead:

- **Coverage traces use MAME's default loop-condensed trace**, streamed
  through a FIFO into `mame/parse_trace.py` (no GB-scale raw file;
  `mame/run_trace_fifo.sh`). Condensed 10 s smoke: 17.7 s wall, 80% speed,
  unique PCs a superset of the 5 s noloop set (1,177 vs 649, 0 missing).
- **Caveat:** condensed counts are *not* true execution counts (loops are
  logged once per condensation). `*_hot.txt` / `*_disp.txt` are therefore
  relative weights only. True hot/idle evidence comes from the noloop
  smoke (§4) and harness per-PC counts (`harness/counts_attract_final.txt`,
  idle spin removed by construction).

## 3. Coverage

| run | emu | condensed lines | unique PCs | jump targets | new vs prev |
|---|---|---|---|---|---|
| attract | 150 s | 8,655,064 | 4,988 | 1,333 | 4,988 |
| gameplay 1P | 150 s | 9,874,371 | 5,953 | 1,595 | +1,805 |
| gameplay 2P | 120 s | 9,782,872 | 5,421 | 1,447 | +45 |
| **merged** | 420 s | 28,312,307 | **6,838** | 1,864 | — |

All PCs in ROM, 0 non-ROM. IRQ2 handler `0xB6A` count 24,953 ≈
420 s × 59.64 Hz, confirming frame accounting.

Vs M1 static translation (9,805 insns): merged executes 5,327 of them
(54.3%); **1,511 executed PCs were not in the static set** (83 runs;
largest 0x5E1A–0x5F90, 0x696E–0x6AAE, 0x6320–0x6434) — computed-jump /
`lea ($6,PC),An; bra` trampoline code, including the main task entry
0x3F50 itself and the RAM-test return addresses (0x133FA etc., which is
why the M1 build `cpu_bad`s in boot at 0x133FA). The other ~46% of static
insns are speculative decodes / unreached paths (later stages, endings,
service mode, other modes) — not proven dead.

2P added only 45 PCs over 1P+attract: versus code is mostly shared.

## 4. IDLE_PC = 0x9F2

Same Capcom cooperative scheduler family as KotR (0xDC8 there), shifted:

```
0x9C6  clr.b  (-$7EAA,A5)     ; clear VBlank flag $FF0156
0x9CA  lea    (-$7FAA,A5),A0  ; task table $FF0056, 16 tasks, stride 0x10
0x9CE  move.w #$F,D0
0x9D2  move   #$2600,SR       ; IPL6
0x9D6  tst.b  (-$7EAA,A5)     ; VBlank flag?
0x9DA  bne    $9C6
0x9DC  move.b (A0),D1 / cmpi.b #$4,D1 / bcc $A06   ; state>=4 -> dispatch
0x9E6  move   #$2000,SR       ; IPL0, only IRQ window in scan
0x9EA  lea    ($10,A0),A0
0x9EE  dbra   D0,$9D2
0x9F2  move.w D0,-(A7)        ; <-- empty scan exit = IDLE_PC
0x9F4  moveq  #$20,D0 / moveq #$0,D1
0x9FC  jsr    $E58            ; idempotent sprite-RAM fill $90A000 (32 words)
0xA02  move.w (A7)+,D0
0xA04  bra    $9C6
```

Evidence: noloop smoke (5 s) — scan body 0x9D2–0x9EE executed 463,259×,
0x9C6 28,971×, i.e. the spin is the scan; merged condensed counts —
0x9D2 180,810 (hottest), 0x9C6 73,770, **0x9F2 50,464**, dispatch 0xA06
76,609. Unlike KotR's bare `bra`, the empty-scan exit calls 0xE58, which
only fills $90A000 with a fixed pattern when enabled (idempotent, no
readback): returning at 0x9F2 once per frame and executing the fill once
on resume (translator `R_` label) preserves semantics. At 0x9F2 IPL=0
(last SR write 0x9E6), so the next `cpu_run()` IRQ2 is always accepted;
resume cannot re-trigger idle without a scan in between. Runtime contract
as KotR: boot `cpu_run()` to idle, then per frame `C.irq=2; cpu_run()`.

Translator change: `tools/x68w_kotr.py` `IDLE_PC = 0x9F2` (M1 backup kept
as `tools/x68w_kotr_m1_backup.py`).

## 5. Translator re-run

Three runs (logs `work/run_m2*.log`):

1. MAME merged exec_pcs only: 12,025 insns / 3,106 labels / 2,829 dispatch,
   OVERLAP 0 (`work/prog_exec_mame_only.c`).
2. \+ harness-executed PCs (merged2, 7,685 exec PCs): 11,933 / 3,736 / 3,524.
   Harness gameplay then hit `cpu_bad 0xBF3E` (pointer-table target at
   0xBF2C misdecoded as data; never executed in MAME traces).
3. \+ seed 0xBF3E (`work/extra_seeds_m2.txt`): **final
   `work/prog_exec.c` 11,957 insns / 3,741 labels / 3,525 dispatch,
   OVERLAP 0**, gcc `-DHOST -fsyntax-only` 0 errors, 1.5 MB.

Successor rediscovery in each run found the exec successors the static
pass missed (180/183 missing → 0). No ERR lines in any run.

## 6. Host harness boot + attract

`harness/harness.c` adapted from KotR M5: ROM 256 KB, page 0x80 shadow,
gfx RAM 0x900000–0x92FFFF real backing, WRAM 64 KB aliased with `WRP`,
inputs active-low 0xFF stub (+ optional coin/start/play pulses), sound
latch 0x800181/0x800189 record-only, CPS-B multiply stub present but
**never read** (`mul=0` — no 0x800142 accesses in attract/gameplay;
Pnickies may not use it). `make` builds with `prog_exec.c` +
`-DPNICK_IDLE_BUILD` (TRACE hook must not longjmp on the R_ resume;
see harness.c comment — getting this wrong halves task rate).

Attract run (`harness/run_attract_final.log`):
`./harness --frames 9000 --pcs-out … --counts-out … --gfx-out …`

- Boot: reset 0x89A → RAM test 0x133CE (639k insns) → init 0x94A →
  SR=2000 → main task 0x3F50 created → first idle 0x9F2 after
  **703,874 insns, 456 unique PCs**, IPL 0. IRQ2 handler first at frame 1.
- 9,000 frames: **28,114,681 insns, 5,022 unique PCs, 9,001 idle returns,
  9,001 scans (1/frame), 19,206 task dispatches, 9,000 IRQs, 0 bad,
  0 unmapped, 0.97 s wall.** Per-frame insns ~2,800 (how-to demo) with
  spikes to ~18k on scene changes — puzzle load is light, as M1 predicted.
- **PC-set vs MAME attract: 4,987 / 4,988 reproduced (99.98%).**
  Harness-only 35 PCs: reset 0x89A (MAME trace starts later) + a
  0x5032/0x60AE–0x612C sound-table path (DIP/sound-stub divergence,
  same shape as KotR's). MAME-only: 0x4F66.
- I/O pages: read ROM 00–02, 80, 90, 91, FF; write 80, 90, 91, FF.
  Page 0x91 *is* used here (scroll/sprite RAM at 0x910000/0x914800),
  unlike KotR. Sound latch written ~every other frame, last value 0xFF
  (stop/idle) — demo sounds are DIP-off by default; no music commands
  observed in attract.
- Gfx RAM + WRAM + CPS shadow dumped at frame 9000
  (`harness/gfx_attract_final.bin{,.wram,.page80}`) for the M3 renderer.
  **No harness-rendered screenshot yet** — attract screenshots in §1 are
  from MAME; CPS-B layer rendering is M3 work, not claimed here.

Gameplay harness (`--coin 420 --start 540 --play-from 900`, 9,000 frames):
completes with 0 bad, 5,829 unique PCs, 26,709 dispatches. Coin/start
pulses on 0x800018 bits 0/4 work (unique PCs jump after frame 420).
**Direction/button bit mapping is a guess** (applied to 0x800000/01):
harness gameplay shares only 4,422 PCs with MAME gameplay and has 1,407
harness-only, so it took a different menu/game path. Input mapping must
be derived properly (read the IRQ input decode at 0xCE4/0xD92) before
gameplay PC comparison means anything. It did usefully find the 0xBF3E
stub (§5).

## 7. Gaps / next steps

1. **384→320 layout** (§1): playfields at both edges; needs re-layout
   design, the main new risk vs M1.
2. **Input decode**: derive P1/P2 port/bit mapping from 0xCE4/0xD92 +
   MAME ioport definitions; re-verify harness gameplay vs MAME.
3. **Coverage tail**: later stages/opponents, endings, continue/game-over
   (gameplay stack was still growing at 90 s; 150 s run may include a
   game over — not verified by snapshot), service mode, difficulty DIPs.
   Static-only insns are ~46%; expect more stubs like 0xBF3E.
4. **Graphics**: gfx.bin assembly (2 MB, 8-plane interleave order to
   prove vs MAME `:gfx` dump, KotR M5 method), CPS-B layer/priority
   registers for this B-board, tile/sprite render in harness first.
5. **Sound**: YM2151→YM2612 + OKI as KotR; first enumerate sound commands
   (demo-sounds DIP on / gameplay) — attract latch traffic was only 0xFF.
6. **Split build + SH-2**: single-file only so far; hot weights are
   condensed-trace approximations, harness counts are the better profile.
7. Frame pacing at 12 MHz: per-frame insns are low (~2.8k attract);
   SH-2 headroom looks ample, unverified on hardware/PicoDrive.

## Files

```
pnickj-32x/
  MILESTONE2.md                  this report
  tools/x68w_kotr.py             IDLE_PC=0x9F2 (backup: x68w_kotr_m1_backup.py)
  mame/
    roms/pnickj.zip              copy of the reference file (SHA-1 verified)
    roms_extra/pnickj/ioc1.ic7   260-byte zero placeholder (NOT a ROM dump)
    coverage.lua  run_mame.sh  run_trace_fifo.sh  parse_trace.py  merge_exec.py
    probe_attract{,_mame}.log  probe_gameplay{,_mame}.log  traces_m2.log
    snapshots/attract_probe/  snapshots/gameplay_probe/
    snapshots/m2_{attract,gameplay}_probe_contact.png
  work/
    attract_/gameplay_/gameplay2p_{exec_pcs,hot,disp,stats}.txt (+lua/mame logs)
    merged_{exec_pcs,hot,disp}.txt  merged_diff.txt  merged_new_pcs.txt
    merged2_exec_pcs.txt          merged + harness-executed PCs (7,685)
    smoke_{exec_pcs,hot,disp,stats}.txt        5 s noloop (idle evidence)
    smoke_cond_*.txt                          10 s condensed (method check)
    static_pcs.txt  extra_seeds_m2.txt
    prog_exec.c                   final: 11,957 insns, IDLE 0x9F2
    prog_exec_mame_only.c         run 1 (12,025 insns)
    run_m2.log  run_m2b.log  run_m2c.log  syntax_m2.log  rt.h
  harness/
    harness.c  Makefile  build_m2*.log
    run_attract_final.log  pcs_attract_final.txt  counts_attract_final.txt
    gfx_attract_final.bin{,.wram,.page80}
    run_gameplay_final.log  pcs_gameplay_final.txt  gfx_gameplay_final.bin*
    (earlier run_*9000*.log kept as iteration evidence)
```

No ROM, trace, screenshot, or derived game code was uploaded, shared, or
published. The only fabricated file is the 260-byte zero `ioc1.ic7`
placeholder outside the reference ROM set.
