# PNICKJ 32X — Milestone 1: inventory + translator feasibility

Date: 2026-12-13 (Taipei). ROM: the reference `pnickj.zip` (751 KB zip,
SHA-1 6942354c3a8fc95f7dab3ee447fa379c65c5aabc), private research only,
not distributed. Pipeline: KotR M1–M16 translator
(`kotr-32x/tools/x68w_kotr.py`), IDLE disabled.

## Identity

**Pnickies (Japan 940608)**, Capcom 1994, Compile-licensed Puyo Puyo-style
falling-block puzzle. MAME set `pnickj`, driver `capcom/cps1.cpp`,
machine `cps1_12MHz`: MC68000 @ 12 MHz, Z80 @ 3.58 MHz,
**YM2151 + OKI MSM6295, mono — no QSound, no CPS-2 encryption.**
384x224 @ 59.64 Hz, 2P, 8-way + 3 buttons (effectively L/R/down + rotate).

This is plain CPS-1, same family as Knights of the Round — not CPS-2
as the 1994 date might suggest.

## Inventory (28 files, 2,688,929 bytes uncompressed)

| files | size | role |
|---|---|---|
| `pnij_36.12f` (even), `pnij_42.12h` (odd) | 2 × 128 KB | 68000 program → interleaved `prg.bin`, **256 KB total** |
| 16 gfx files (`pnij_01/02/05/06/09/10/13/14/18/19/26/27/32/33/38/39`) | 16 × 128 KB | graphics region **2 MB** (ROM_SKIP(7) 8-plane interleave) |
| `pnij_17.13b` | 64 KB | Z80 sound program, starts `F3 ED 56`, "version 4.25" string; second half mostly FF |
| `pnij_24.12c`, `pnij_25.13c` | 2 × 128 KB | OKI samples, 256 KB (~33% FF fill) |
| `buf1 ioa1 prg1 rom1 sou1 iob1.12e c632.ic1` | 7 × 279 B | PAL dumps |

Missing vs current merged set: PLD `ioc1.ic7` and `pkb10b.1a`
(same situation as knights' missing PLD; MAME trace may need a
zero placeholder on a second rompath — pipeline itself does not).

Vector table clean, no encryption: SSP 0xFF23AA, reset PC 0x89A,
exception handlers 0xC0–0x140 ascending, IRQ2 handler 0xB6A.

## Translator run (static discovery, vector seeds only)

```
discovered 386 new insns from 13 seeds
pointer tables: 1188 candidate targets, discovered 5264 insns
jump tables: +145/+85/+47/+7 targets
OVERLAP 0
insns 9805 labels 2283 dispatch 1696
(no ERR lines)
prog_single.c 1.2 MB
```

Compare: KotR M1 53,992 insns; SFZCH M1 43,355 insns + 3 ERR.
**Pnickies is ~5.5x smaller than KotR and the cleanest first run yet —
zero ERR, zero overlap.** the small-title instinct was right: this is the
high-achievement, fast-convergence title.

## Why this one should converge fast

1. **Cart fit without heroics.** Program 256 KB + gfx 2 MB + OKI 256 KB
   ≈ 2.5 MB of assets vs 4 MB cart. Unlike SFZCH (8 MB gfx, selective
   packing mandatory, SSF maybe), Pnickies likely fits with a
   KotR-style static pack, possibly near-complete gfx.
2. **Puzzle render load.** Two playfields of falling blobs, mostly
   static background, few sprites, no scrolling camera, no large
   character animation. The KotR render-rate / afterimage /
   missing-tile pain (M12–M16) should mostly not apply.
3. **Sound is the solved part.** YM2151→YM2612 + OKI PWM exactly as
   KotR; mono, no QSound, no announcer. Z80 driver family same
   (`F3 ED 56` header).
4. **Coverage should close quickly.** 9,805 static insns; attract +
   1P/2P gameplay traces (KotR M2–M4 method) cover a puzzle game's
   state space far more completely than a beat-'em-up's stages.
5. 384→320 horizontal crop: playfields are centered in Puyo-style
   layout, so side cropping is cosmetically safer than KotR's
   walk-off-screen problem. Verify against attract screenshots.

## Honest gaps / risks

1. **No boot/attract yet.** Static coverage only; MAME exec trace +
   idle PC + harness adaptation still needed. Not claimed playable.
2. CPS-B video chip variant for this B-board (88622B/89625B uncertain
   per MAME driver comment) may differ from KotR's CPS-B-21 register
   behavior; check layer/priority registers during harness boot.
3. 12 MHz 68000 (vs KotR 10 MHz) — recompiled SH-2 should absorb it,
   puzzle logic is light, but frame pacing must be verified.
4. Japanese text rendering is in gfx tiles, no extra work expected.

## Verdict

M1 excellent. Recommended order swap confirmed: **Pnickies before
SFZCH** for a fast, complete 32X win; SFZCH's graphics packing remains
the long pole afterwards. Next: MAME attract trace for coverage +
idle PC, then host harness boot (KotR M5 method).
