# PNICKJ 32X — Milestone 3: playable SH-2 ROM (MAME-verified)

Date: 2026-12-13 (Taipei). Built from the reference
`pnickj.zip`; the ROM contains game assets and must NOT be distributed.
Pipeline: KotR 32X M8–M16 (SH-2 runtime / renderer / Z80 player / PWM /
mkrom / verify), adapted in `work/m3int/`.

## Verdict

**Playable ROM built and verified booting in MAME 32X**: attract, title,
how-to demo, 1P gameplay (menu → both playfields → NEXT/SCORE, score
changes, pieces stack) and 2P versus entry all run with `dbg_bad=0`,
logic at 60 fps. Display update rate is the known weakness: ~2.8 fps in
gameplay under MAME (dirty-cell renderer; see §6). PicoDrive / real
hardware are **unverified — pending real-emulator retest**.

- ROM: `work/pnickj32x_m3.32x` (4 MB)
- SHA-1: `cd9f091cdeb8d90e83a8a67e129f6d9190552d99`
- `tools/verify.py`: ALL PASS (size, header, checksum, every cart region
  byte-identical to its source, module block)

## 1. CPS-B layout (proven vs MAME snapshots)

Host renderer (`work/m3int/host_render.py`) vs MAME attract snapshots:
**98.13% pixel match @f900, 98.12% @f3600, 90.27% @f600** (f600 diff is
animation/obj-buffer timing).

- CPS-A regs: obj base 0x9000/0x9040 double buffer (reg 0x800100),
  s1 0x9080 (reg 0x800102; alternate 0x9180 seen, handled via reg value,
  untested on screen), s2 0x90C0, s3 0x9100, rowscroll/other 0x9158
  (0x800108), palette 0x9140 (0x80010A). Scroll regs s1 ffc0/0100,
  s2 ffc0/0300, s3 ffc0/0700. CPS-B 0x800166=0x12CE, 0x800170=0x003F,
  layer ctrl 0x800122 derived from DIP (IRQ 0xD92).
- Gfx RAM offsets from 0x900000: obj 0x0000/0x4000, s1 0x8000, s2 0xC000,
  s3 0x10000, palette 0x14000 (4 pages × 512 entries), rowscroll 0x15800.
- **Palette pages proven by brute-force group-offset match: obj page0,
  s1 page1, s2 page2, s3 page3.** Value = brightness nibble + RGB
  nibbles (F = full, E during fade).
- Tiles: s2/obj 16×16 code direct, s3 32×32 code direct, s1 8×8 = 64 B
  unit left half (code*64, group stride 2). Blank codes s1 0x20,
  s2 0x1800, s3 0xC00. Attr: palette = attr&31, flipX 0x20, flipY 0x40,
  obj multi-tile size in attr high nibbles. Draw order s3 → s2 → obj
  (reverse table) → s1. Geometry: x = c*ts − (regx+64),
  y = r*ts − (regy+16).

## 2. Input mapping (proven by MAME ioport probe)

- 0x800001 = P1, 0x800000 = P2; bits R=01 L=02 D=04 U=08 B1=10 B2=20
  B3=40, active-low.
- 0x800018 system: coin1=01, coin2=02, start1=10, start2=20.
- DIP defaults (MAME-measured): 0x80001A=FF, 0x80001C=FC, 0x80001E=DF.
- IRQ decode 0xCE4/0xD92/0xD80 as documented in M2; idle PC 0x9F2.
- Pad mapping: D-pad; A/X = B1, B/Y = B2, C = B3; START edge = coin pulse
  then start pulses; MODE = coin. Both pads wired (MD pad1 → COMM0,
  pad2 → COMM8).

## 3. Architecture (`work/m3int/`)

- `sh2/`: crt0/mars/rt from KotR m16int; new layout/mem/pad/render/main;
  `pwm.c` adapted from KotR pwm_oki (OKI pack at cart 0x320000, 44 SFX
  from `work/snd/sfx_tab.csv`, no loop retrigger).
- `md/`: boot.s adapted from KotR (MD display off, both pads, BGM cmd
  forwarding 0x01–0x4B + 0xF0 stop), title `PNICKIES 32X M3`,
  module `PNICK32X`.
- `sndpack/`: KotR Z80 player (song index 0x1100, 16-bit cmd*8);
  P7BG bundle 47 songs, spread via KotR m8_spread with **unspread
  exceptions cmd 20/27/29** per `analysis/SOUND.md`; blob 291,683 B,
  SHA-1 `49be2c4872fb18f096cb9b026eef599aa5cebd19`.
- OKI pack: pnij_24+25 first 176,156 B, SHA-1
  `09f71a1be771c645026b12a93c0cee325b82baa6`, phrases 1–52 sanity-checked.
- Sound routing (master): latch 0x800181 queue; cmd ≥0xF0 stop-all
  (F0/F7) else drop; else mod 0x68; SFX 04–17/50–67 → PWM;
  BGM 01–03/20–4B → COMM2 one per vint; rest drop+count.
- Logic: master vint = snapshot packet + pad + `C.irq=2` cpu_run to idle
  0x9F2 + sound drain. Slave = renderer + PWM IRQ.
- COMM arbitration: 0 pad1, 2 BGM cmd (MD acks), 4 OKI drum event
  (cpu_bad overwrites + COMM6=0xBAD0), 6 bad marker, 8 pad2,
  10 lframes, 12 snd_count, 14 render_count.

### Cart layout (4 MB)

| Offset | Content |
|---|---|
| 0x000000 | md.bin |
| 0x006000 | Z80 player |
| 0x008000 | sh2.bin lo (~15 KB) |
| 0x020000 | BGM blob (291,683 B) |
| 0x080000 | prg.bin 256 KB |
| 0x0C0000 | gfx_packed4.bin 2 MB |
| 0x2C0000 | translated rom.bin (~379,596 B, exec VMA 0x022C0000) |
| 0x320000 | OKI pack 176,156 B |

### SDRAM layout

Stacks 0x06000000, lo 0x06001000–0x7FFF, gfx backing pages 90/91
0x06008000–0x27FFF, WRAM 0x06028000–0x37FFF, packets 0x26038000
(2 × 0x3800 cache-through), handshake 0x2603F000, PWM queues
0x2603F100+, HIST 0x2603F800.

## 4. Renderer

- Master snapshots a packet in vint (obj 2 KB + s1 49×29 + s2 25×15 +
  s3 13×8 entries + palette 2048 + origins from scroll regs).
- Slave renders back FB, packed-pixel 320×224, **384→320 squeeze
  dest x → src x*6/5** — both playfields stay fully visible (no crop;
  verified in screenshots), text readable.
- CRAM slots allocated on demand per palette entry, reset on palette
  hash change, overflow = nearest colour. Observed ≤165 slots in
  gameplay, overflow 0.
- Dirty-cell rendering (16×16 cells, per-FB-buffer previous state:
  s2/s3/obj entries + s1 non-blank list; redraw cell = full layer stack
  clipped to cell, only intersecting tiles). Blit uses a precomputed
  src_of_dx[320] table, per-tile lazy slot16 table, word-wise FB writes.
- Slave waits vblank, uploads CRAM (256 words), flips FS, waits FS
  change + FEN clear. DISPMODE = MODE_256 | PRIO_32X, MD planes off.

## 5. Verification (MAME 32X, `run_mame.sh`, bots attract/play/play2p)

| Run | Frames | Logic | dbg_bad | Result |
|---|---|---|---|---|
| attract | 3600 | lframes 3506-ish, 60 fps | 0 | title + how-to demo correct, silent after boot (demo sound DIP off, expected) |
| play (1P) | 2400 | lframes 1703 @f1800 | 0 | menu ひとりであそぶ/ふたりでたいせん, gameplay both playfields, NEXT/SCORE, score 0→100, pieces stack, SFX triggers >0, voice mask active |
| play2p | 2400 | lframes 1703 @f1800 | 0 | 2P versus entered, both pads read (pad2 activity observed) |

- `gfx_bad=0`, `io_bad=1` (one benign probe), `missed=0`, slots ≤165,
  overflow 0 in all runs.
- Sound: harness confirms command routing (F0 stop, 01 jingle @f429,
  28 BGM @f903, SFX 63/64/04/06/08…). WAV analysis: gameplay AC RMS
  ~810–867 (DC mean ≈ −9650 PWM centre, same as KotR); attract silent
  after boot as expected. **No listening test** — correct song, drum/SFX
  balance unverified.
- Screenshots: `work/m3int/snap_final_attract/32x/` (0000 title,
  0003/0006 how-to), `work/m3int/snap_final_play/32x/` (0002/0004
  gameplay). No dirty-cell artifacts (stale tiles/seams) visible.
- PWM underrun counter ≈ IRQ count (FIFO empty at IRQ entry in MAME;
  same mechanism as KotR, not judged a bug).

## 6. Known limitations / unverified (honest list)

- **Render rate**: gameplay ~28 renders/600 logic frames ≈ **2.8 fps
  display in MAME** (title/menu much faster, dirty cells small). Logic,
  input and sound run at 60 fps; the falling piece display lags ~0.35 s.
  Dirty cells in gameplay ≈197/336, dominated by obj marking
  (~147 cells/render: large animated characters). Full-frame blit was
  worse (~2.6 fps demo); dirty-cell v2 + blit v2 is the current best.
  Next-step options if pursued: master+slave split rendering, MD VDP
  plane for s3 background, background cell cache. PicoDrive/real HW
  FB/cart wait states may differ — **unverified, pending real-emulator testing**.
- PicoDrive / real hardware: not tested at all.
- Sound: no listening verification; cmd 20/27/29 unspread burst
  behaviour, 0xF8 semantics dropped, drum/SFX balance unknown.
- Priority bits attr&0x80 ignored; layer-enable regs assumed all-on;
  rowscroll ignored; s1 alternate base 0x9180 handled via reg but
  untested on screen.
- Coverage tail: later stages, endings, service mode, continue/game-over
  paths untested (prog_exec.c coverage gaps from M2 remain);
  `cpu_bad` may still appear there.
- Generated ROM contains game assets — do not distribute.
