# Pang!3 32X — Milestone 3 (SH-2 integration ROM, SSF 8MB)

The generated ROM contains game assets; do not distribute it.

## Verdict

M3 integration ROM built and verified as far as this environment allows:
logic 60fps, attract/play/2P-start bots `dbg_bad=0`, SSF bank-switch
protocol exercised end-to-end, BGM/SFX/drums audible in WAV captures.
Two honest blockers remain:

1. **MAME 0.264 segfaults loading any >4MB 32X cartridge** (proven
   independent of this ROM: the pnickj M3 ROM padded to 8MB, and 5/6/7MB
   truncations of this ROM, all segfault; 4MB loads fine). The final
   8MB SSF ROM therefore could not be run in MAME here. Verification
   used a 4MB re-banked test variant (below). **PicoDrive SSF behaviour
   is unverified — real-emulator testing is the deciding check.**
2. **P2 movement crashes**: with P2 start + P2 left/right input the
   translated program jumps to data address `0x0C308A`
   (`dbg_bad=800c308a`, logic halts ~frame 990). P2 start + P1 play,
   and P2 shot-only, run clean. Root cause not yet isolated (harness
   2P movement is clean, so input timing/mapping or a coverage gap in
   the SH-2 build); recorded as a known issue, not hidden.

## ROM

- Path: `work/pang332x_m3.32x`
- Size: 8,388,608 B (8MB SSF)
- SHA-1: `69218ae6a92327413bf55ab0c3aae4e24b2fddbd`
- Header: `SEGA SSF`, title `PANG!3 32X M3`, serial `GM PANG32X-1`,
  ROM end `0x007FFFFF`, checksum `0xB630`
- Build: `work/m3int/build.sh` (prog_exec.c SH-2 compile ~5 min first
  time, cached after); `tools/verify.py` **ALL PASS** (size, header,
  checksum, ROM end, every region byte-identical to source, module
  block, SH-2 lo + translated rom present in cart).

### Cart layout (512KB SSF slots)

| File offset | Content | Size |
|---|---|---|
| 0x000000 | MD boot (68000) | 3,474 B |
| 0x006000 | Z80 BGM player | 8,192 B |
| 0x008000 | SH-2 lo (runtime/renderer/PWM) | 17,276 B |
| 0x010000 | BGM streams blob (17 songs, drop-echo) | 263,802 B |
| 0x058000 | prg.bin (decrypted 68000 program/data) | 1,048,576 B |
| 0x158000 | translated rom (prog_exec.c) | 802,852 B |
| 0x220000 | OKI pack (24-bit phrase addresses) | 306,014 B |
| 0x280000 | gfx packed4, full 4MB, no compression (file banks 5–12) | 4,194,304 B |
| 0x680000 | padding (FF) to 8MB | |

Slots 0–4 are fixed identity banks (all code/data/BGM/OKI); slots 5–7
are the gfx window, LRU-managed over the 8 gfx banks. Fixed-region
content may cross slot boundaries because those slots never switch.

### SSF bank-switch protocol

Following the WoF_32X (MANA) precedent: the switch routine runs from
MD RAM (RV=1 takes the cartridge away from the 32X), writes the SSF
slot register `0xA130FB/FD/FF`, RV=0, then rewrites `0xA15105`
(2 then 3) so PicoDrive maps the new bank into the SH-2 0x900000
window. Coordination: slave renderer requests via COMM14
(`0x8000|slot<<8|filebank`), masks interrupts while waiting (so the
PWM IRQ cannot read cart OKI during RV=1); MD main loop services the
request first, CMD-interrupts the master, waits for the park ack on
COMM12 (`0xA55A`), runs the switch, releases the master (`0xFFFE`),
then acks the slave. Master parks with SR I=15 so no VINT logic runs
from cart mid-switch. Slave purges its cache after each switch.
Boot order matters: `bank_id` (slots 5–7 = file banks 5,6,7) runs
after the M_OK/S_OK handshake wait and before releasing the SH-2s
(WoF order); running it before the wait left the MD stuck re-waiting
for M_OK in MAME.

Self-test: before the render loop the slave switches in every gfx
bank and checks 4 distinctive u32s per bank against a generated table
(`tools/mkssf_test.py`). In the 4MB test variant (banks 3,4,5 present)
this read **12/12 correct, 0 bad** through the window, and gameplay
ran ~4.3 switches/render with zero timeouts. Reading banks above 4MB
in the final ROM is exactly the part MAME cannot test here.

## Renderer

pnickj dirty-cell renderer adapted: 384→320 squeeze, Pang CPS-B
layout (obj double buffer, s1/s2/s3, palette pages obj0/s1=1/s2=2/
s3=3, brightness nibble in palette entry), draw order from CPS-B
`0x800166` (0x078E title/gameplay: s2, s3, obj, s1; 0x06CE demo:
s3, s2, obj, s1), blank codes s1 `0xA020` / s2 `0x3800` / s3
`0x1800`, obj attr-hi `0xFF` disabled. Stale-obj gap from M2 is
retained honestly: stale title-logo entries in the gameplay obj
buffer are drawn (MAME arcade does not show them; reason still
unknown).

One structural change was forced by SSF: a single cell needs 4–5 gfx
banks (s2 3/4, s3 6, obj 0/3/4, s1 5) but the window holds 3, so
per-cell full-stack drawing thrashed at ~117 switches/render and
4.6fps display. The renderer now draws **layer passes** (back scroll,
front scroll, obj, s1; painter order unchanged), grouping cells by
that layer's bank mask within each pass: ~4.3 switches/render.
Selection is capped at 64 cells/flip total (priority first, rotating
start; unselected cells stay pending).

Measured display rate (MAME, 4MB test variant): attract/title
~17–23fps, gameplay **~5.8fps** (58 renders per 600 logic frames),
logic a full 60fps throughout. Gameplay render cost is slave blit
work, not switching. This is better than pnickj M3's ~2.8fps but
still the known weak point; M4 optimisation candidate.

Screenshots from the test variant show correct structure (title
background/logo placement, HUD, borders, demo stage) but tiles from
gfx banks absent in the 4MB variant (0,1,2,6,7) alias to bank 3, so
scenes are partially garbled. Final-ROM visuals are therefore
**not** screenshot-verified; host renderer (M2, 99.9% title /
~96–97% gameplay pixel match) plus the shared pnickj pipeline are
the evidence, pending PicoDrive.

## Sound

Routing per `work/snd/routing.csv` / `sfx_tab.csv`: 17 BGM songs to
the Z80 YM2612 player, 78 SFX commands to PWM OKI (95 scheduled
events incl. multi-trigger sequences, delays and stop masks),
F0/F7 stop, F8 fade-in, F9 fade-out, FA tempo ×2.69, 156 commands
dropped (echo/unmapped). Z80 player timer halved for the 2.0025ms
tick. Fade is implemented as a TL-offset ramp (~2s, 127 steps) with
a TL shadow; tempo via Bresenham pending-tick scaling; both reset on
new BGM. Whether the game actually sends F8/F9/FA is unverified (no
latch tap was captured). OKI phrase addresses are full 24-bit
(pack >256KB; no `&0x3FFFF` truncation).

WAV evidence (45s captures, test variant): attract AC RMS 462,
play AC RMS 1144, 2P-start AC RMS 1146 (DC ≈ −9850 is the PWM
centre). BGM+SFX+drums are present at plausible level; **no listening
test** — tempo/timbre correctness is unverified.

## EEPROM / input

93C46 emulation from the harness runs on the master SH-2; a blank
(all-FFFF) EEPROM is initialised by the game itself to defaults
(ee_reads=128, ee_writes=128 incl. erases, matching harness).
**Not persisted**: the SSF cart has no SRAM, so settings/high scores
reset at power-off. Input: P1/P2 direction+shot (A/B/C/X/Y all shot,
1-button game), START edge = coin-then-start pulse sequence,
MODE = coin. Idle catch-up tick at `0x2091C` implemented with the
M2 condition (catchup_count=8 in play, 14 in 2P).

## MAME verification (4MB test variant)

`TEST4M=1 ./build.sh` builds `build/pang3_4mtest.32x`: same fixed
region, gfx banks 3,4,5 at file banks 5,6,7, slave compiled with
`SSF_TEST4M` bank mapping (other banks alias bank 3). Bots run
2400 frames each via `run_mame.sh` + `probe_m3.lua`:

| Bot | logic | dbg_bad | render/flip | SSF switches | ssf_test | snd/pwm |
|---|---|---|---|---|---|---|
| attract | 60fps | 0 | 771 | 723, 0 timeout | 12/0 | snd 12 |
| play | 60fps | 0 | 552 | 719, 0 timeout | 12/0 | snd 184, pwm_trig 191, sfx 39 |
| play2p (start only) | 60fps | 0 | 561 | 671, 0 timeout | 12/0 | snd 188, pwm_trig 191 |
| play2p (P2 movement) | halts ~f990 | `800c308a` | — | — | 12/0 | — |

Slots ≤251/256, overflow 0, badcode 0, gfx/io_bad 0, missed 0 in all
clean runs.

## Known limitations / unverified

- **PicoDrive SSF: unverified, awaiting real-emulator testing** (8MB cart,
  bank switching into the 0x900000 window, final visuals).
- MAME 0.264 cannot load >4MB 32X carts (segfault, ROM-independent);
  final 8MB ROM never executed in an emulator here.
- P2 movement crash (`0x0C308A`) — see verdict.
- Gameplay display ~5.8fps (logic 60fps).
- Stale-obj entries drawn (M2 gap retained).
- Fade/tempo implemented but game-side use unverified; no listening
  test for BGM tempo/timbre.
- EEPROM not persisted across power-off.
- Coverage tail: later stages, ending, service mode, continue path
  may still hit translator stubs (static insns not yet executed are
  not dead code).
