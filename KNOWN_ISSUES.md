# Known issues

Honest status: **image and controls are done; display lag is not.**
Logic runs at 60 fps in both games; the visible frame does not.

## Shared

- Renderer runs on the slave SH-2 only; master SH-2 is mostly idle.
  Full 384x224 redraw every vint is beyond one SH-2 with this
  blitter, hence ~11-12 fps flips and stepped motion. Splitting
  rendering across both SH-2s is the next lever (needs
  cache-coherence design for shared clip/slot state).
- Sound tools included, counters advance in MAME, but no listening
  sign-off; treat BGM/SFX as experimental.
- Coverage tails (later stages, ending, service mode) may hit
  translator stubs. Research snapshot, not a one-command build;
  some steps are documented in `*/docs/MILESTONE*.md` only.
- PicoDrive is stricter truth than MAME; final retests pending.

## Pnickies (M5)

- Gameplay flip ~12.1 fps in MAME (121/600), display lag 4-6 logic
  frames. Side characters update in budgeted pieces; may flicker.
- Full renders on large palette changes cause an occasional long
  flip. PWM TM=3 (sound-lag mitigation) costs renderer time.

## Pang! 3 (M4)

- Gameplay ~665 flips/3600 logic frames (~11 fps) in MAME;
  attract ~989/3600. Graphics LZ chunk-decode cache misses are the
  bottleneck; larger cache / chunk tuning is the candidate fix.
- P2 movement crashes at `0x0C308A` (P2 start + P1 play, and P2
  shooting, work). Root cause not isolated.
- EEPROM (93C46) emulated but not persisted; stale-obj gap kept;
  fade/tempo game-side use unverified.
- M3 SSF 8 MB build black-screened after title on PicoDrive; M4 is
  plain 4 MB with no mapper. Do not resurrect the SSF layout
  without retesting the SH-2 cart window beyond 4 MB.
