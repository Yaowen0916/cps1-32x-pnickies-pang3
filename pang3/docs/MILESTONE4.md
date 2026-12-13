# Pang!3 32X — Milestone 4 (plain 4MB cart, gfx LZ, no SSF)

The generated ROM contains game assets; do not distribute it.

## Why

PicoDrive test of M3 (SSF 8MB): title visible, then black
screen. The title tiles live in gfx banks 0-2 (file banks 5-7,
inside the first 4MB); scenes after the title need gfx banks 3-7
(file banks 8-12, beyond 4MB). The SSF switch protocol itself
acked (the slave's boot self-test switches every bank before the
first frame, and the title rendered), so the failure is the
switched-in data beyond 4MB not being reliably visible to the
slave through the SH-2 0x02000000 cart window on PicoDrive —
tiles read back transparent/black. Rather than debug PicoDrive's
SSF SH-2 window further, M4 removes the mapper entirely.

## Fix

- gfx_packed4 (4MB, full packing, no tile selection) compressed
  with a simple LZ token format in 2KB chunks:
  1,421,613 B blob at cart 0x280000 (index of 2048 u32 BE
  offsets + chunk streams), round-trip verified in
  `tools/mkgfxlz.py`. Fixed region unchanged (ends 0x280000),
  so the whole cart is a plain 4MB 32X ROM: header `SEGA 32X`,
  ROM end 0x003FFFFF, no SSF register writes at boot.
- Slave renderer: `gfx_tile()` replaces `ssf_tile()` — 4-entry
  LRU decode cache (2KB chunks) in gfx-backing scratch
  SD_GFX+0x16000 (zero in all M2 captures; palette ends 0x15FFF,
  Prev at 0x18000). Tiles never cross a 2KB chunk. No COMM14
  switch requests, no master parking, no RV toggling during play.
- Boot self-test kept: distinctive u32s from all 8 gfx banks read
  through the decode cache.

## ROM

- Path: `work/pang332x_m4.32x`
- Size: 4,194,304 B (4MB)
- SHA-1: `7153c0e688da87b1e4e91bf04379af973064a1db`
- Header: `SEGA 32X`, title `PANG!3 32X M4`, checksum `0x0B3C`
- `tools/verify.py` ALL PASS.

## Verification (MAME, final ROM — M3's final ROM could not run here)

| Bot | frames | logic | dbg_bad | gfx self-test | renders/flips |
|---|---|---|---|---|---|
| attract | 3600 | 60fps (lframes 3498) | 0 | 32 ok / 0 bad | 989 |
| play | 3600 | 60fps (lframes 3491) | 0 | 32 ok / 0 bad | 665 |

Screenshots of the final ROM: title correct; after the title the
HOW TO PLAY demo scene renders (not black); play bot reaches
gameplay and GAME OVER with correct tiles/HUD. Sound counters
advance (snd 336, pwm_trig 290 in play run); no listening test.

Display rate is lower than M3's test variant (chunk decode on
cache misses, ~9 decodes/render in attract); logic stays 60fps.
Optimisation candidate if it feels too choppy: larger
cache / chunk-size tuning.

## Known limitations (unchanged from M3 unless noted)

- PicoDrive retest pending — this is the deciding check for the
  black-screen fix. MAME final-ROM evidence is strong but
  PicoDrive is stricter truth.
- P2 movement crash (`0x0C308A`) not addressed in M4.
- EEPROM not persisted; stale-obj gap retained; fade/tempo
  game-side use unverified; coverage tail (later stages, ending,
  service mode) may still hit translator stubs.
