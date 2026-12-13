# PNICKJ 32X — Milestone 5: display update rate (frame skip) fix

Date: 2026-12-13 (Taipei). The generated ROM contains game assets and must NOT be distributed. Trigger: PicoDrive retest of
M4 — vertical lines gone, but frame skip severe, falling piece felt
wrong.

## Diagnosis (measured in MAME, BOT=play, gameplay f1200–f1800)

- M4: 28 renders / 600 logic frames. Worse, the double-packet
  pipeline alternated newest packet / stale packet (slave freed the
  newest slot, then picked the older remaining packet before master
  refilled), so effective new-frame rate was ~14/600 (~1.4fps) and
  the display stepped backwards every other flip — the "wrong"
  falling feel. Display lag ~21 logic frames.
- Dirty marking re-marked every active obj every packet: ~197/336
  cells dirty, dominated by the large animated side characters.
  The falling piece waited behind full character redraws.

## Fixes (slave renderer, work/m3int/sh2/render.c)

1. Single-packet pipeline: master overwrites the one packet each
   vint (unless slave is copying); slave copies it to cached SDRAM,
   verifies seq stable, always renders the newest frame.
2. Blit inner loop: no src_of_dx table, sx steps +1 with carry
   every 5 dest px (384→320 squeeze), magic division by 6, row
   address arithmetic, lazy pen-slot allocation inlined,
   all-transparent tile-row skip.
3. Diff-only marking vs last-seen packet (obj table / s2 / s3 /
   s1 non-blank list): only changed objs mark old+new rects.
4. Budgeted flips: priority cells (playfields/score/NEXT, layer
   changes) draw every flip uncapped; side-character cells draw
   within a 64-cell budget, catch-up first, rotating cursor.
   Selected cells greedy-rectangle-merged, drawn once per rect.
5. Palette animation: master accumulates a changed-entry bitmap
   in the packet; small changes (≤64 entries, no slot sharing
   conflict) update CRAM slots in place instead of slot reset +
   two full renders. Large changes still full-render both buffers.
6. Master computes palette hash during snapshot; u32 entry copies.

## Verification (MAME 32X)

- BOT=play: gameplay 121 renders/600 logic frames = ~12.1fps flip
  (M4 effective ~1.4fps new frames), period ~5 logic frames,
  HS_DONE lag 4–6 frames (was ~21). dirty pending ~38, slots 166,
  overflow 0, badcode 0, dbg_bad 0, missed 0, logic 60fps
  (lframes 1702 @f1800), pwm_trig 125, SFX/BGM present.
- BOT=play2p 2400f: 121 renders/600 in gameplay window, pad2
  active, same zero-error counters.
- BOT=attract 3600f: 2826 renders, title/demo correct, zero errors.
- Screenshots: gameplay complete, both characters fully drawn,
  no vertical lines, no seams, colours correct after in-place
  palette updates (work/m5_gameplay.png).
- WAV: peak 13820, RMS 9779 — sound level unchanged from M4.
- ROM `work/pnickj32x_m5.32x` 4MB, SHA-1
  6afa300a46da1a4f37b3d2d5cd13051334f40c20, verify ALL PASS.
  M4 ROM retained unchanged (a4a4bc0f...), M3 retained (cd9f091c...).
- PicoDrive retest pending: piece should now update every
  flip (~12fps in MAME; PicoDrive timing may differ). Side
  characters may update in pieces under load (budgeted) — check
  whether that reads as flicker. Not claimed fixed until retest.

## Known limits / next if still skippy

- Full renders still occur on large palette changes (3 triggers
  in the gameplay window), causing an occasional long flip.
- Master SH-2 is mostly idle; split rendering is the next lever
  but needs cache-coherence design (shared clip/slot state).
- PWM TM=3 (M4 sound-lag mitigation) costs slave renderer time;
  TM=4 untested against the sound-lag complaint.
