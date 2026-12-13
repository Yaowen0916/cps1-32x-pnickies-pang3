# CPS-1 32X small titles — Pnickies + Pang! 3 conversion tools

Two small Capcom CPS-1 titles converted to Sega 32X with one shared
static-recompilation pipeline, published together as one project:

- **Pnickies** (Japan 940608, Capcom/Compile 1994) — falling-block puzzle
- **Pang! 3** (Euro, Mitchell/Capcom 1995) — balloon-popping action

The 68000 program is translated to C and runs on the master SH-2;
graphics are repacked for the 32X framebuffer; controls are mapped to
32X pads. Sound code (YM2151 music re-synthesised for YM2612 by a Z80
stream player, OKI samples on SH-2 PWM) is included as conversion
tools, but see the honest status below.

**This repository contains no game assets, no ROM, and no BIOS.**
Everything game-derived (translated code, tile packs, BGM streams,
OKI pack, final `.32x`) is regenerated locally from ROM sets you
supply yourself. The produced `.32x` contains game assets and must
not be distributed.

## Thanks first

This work stands entirely on **MANA's** [WoF_32X](https://github.com/ihamana/WoF_32X)
(*Warriors of Fate* 32X): the 68000-to-C static recompiler (the
`tools/x68w_*.py` translators here are adapted from MANA's
`x68/x68w.py`, via the Knights of the Round 32X pipeline), the
CPS-B-21 rendering approach, and the conversion-tool sharing model
itself. Thank you, MANA. These two small titles were chosen because
WoF_32X and Knights of the Round had already solved the hard parts
for the same CPS-1 family.

Also: Karl Stenerud's Musashi disassembler (used by the translator
through `tools/m68k.py`; not redistributed here), MAME (traces,
coverage, verification), and PicoDrive (strict-timing truth —
several regressions only showed there, not in MAME).

## License

CC BY-NC-SA 4.0, same as WoF_32X (this is a derivative work;
ShareAlike applies). Non-commercial only. See `LICENSE` for scope
and exclusions (Musashi, the Sega MARS security block which is
**not** included, and the games themselves).

## ROM sets you must supply (version limits)

Conversion was developed and verified against exactly these sets.
Other regions/revisions are **not** supported: file names, program
layout and coverage seeds differ, and the tools will fail or produce
a broken image. You must provide both files yourself from your own
legally obtained copies; they are not included, linked, or
downloadable from here.

| Game | File | Required version | Reference copy |
|---|---|---|---|
| Pnickies | `pnickj.zip` | MAME set `pnickj`, *Pnickies (Japan 940608)*, CPS-1 12 MHz, YM2151+OKI mono, no QSound, no encryption | 751 KB zip, SHA-1 `6942354c3a8fc95f7dab3ee447fa379c65c5aabc` |
| Pang! 3 | `pang3.zip` | MAME set `pang3`, *Pang! 3 (Euro)*, late CPS-1 12 MHz, YM2151+OKI, bit-shuffle program protection, 93C46 EEPROM | 2.9 MB, 31 files, SHA-1 `60318b6163d455a7853aa2b8c0ac1f314ee36d47` |

Notes:

- The reference sets lack the PLD `ioc1.ic7` (and Pnickies also
  `pkb10b.1a`). For MAME verification runs a 260-byte zero-filled
  placeholder `ioc1.ic7` on a second rompath is enough; the
  conversion pipeline itself does not need the PLD and no PLD
  content ends up in the cartridge image.
- You also need, separately: the 32X MARS security block
  (`port/md/icd_block.inc`, Sega — take it from WoF_32X
  `p1/md/icd_block.inc`; **not included here**), an SH-2 toolchain
  (`sh-elf-gcc`), a 68000 assembler, Python 3, and MAME if you want
  to run the coverage/probe steps.

## Honest status: image and controls done, but laggy

What is finished and verified: **the picture and the controls.**
Both games boot, show title/attract/gameplay correctly, and are
playable with 32X pads (Pnickies 1P/2P; Pang! 3 1P, see below).
Game logic runs at 60 fps in both.

What is **not** finished: **display lag.** The slave-SH-2 renderer
cannot redraw the full 384x224 CPS-1 frame every vint, so the
visible frame updates well below 60 fps and motion steps:

- **Pnickies (M5):** gameplay flip rate about **12 fps** in MAME
  (121 renders / 600 logic frames), display lag 4-6 logic frames.
  Falling pieces update every flip, but side characters update in
  budgeted pieces and may read as flicker. PicoDrive retest pending.
- **Pang! 3 (M4):** plain 4 MB cart, graphics LZ-compressed with a
  4-entry decode cache; gameplay about **665 flips / 3600 logic
  frames (~11 fps)** in MAME, attract about 989/3600. Chunk-decode
  cache misses are the bottleneck. PicoDrive retest pending (M3's
  SSF 8 MB build black-screened after the title there; M4 removes
  the mapper entirely).

Sound conversion tools are included and counters advance in MAME,
but sound is **not** claimed finished: no listening sign-off, and
Pang! 3 fade/tempo behaviour is unverified. Treat BGM/SFX as
experimental.

Other known limits: Pang! 3 P2 movement crashes (`0x0C308A`; P2
start + P1 play and P2 shooting work), EEPROM is not persisted,
coverage tails (later stages, ending, service mode) may still hit
translator stubs in both games. See `KNOWN_ISSUES.md`.

This is a research snapshot, not a one-command release build. Some
intermediate steps (coverage code.json, MAME capture packs, offline
SFX rendering) are documented in `*/docs/MILESTONE*.md` rather than
fully automated; expect to read the milestone notes. That
documentation is deliberately detailed — it is the main thing being
shared. Forks and continuations are welcome under the same license;
the obvious next lever for the lag is splitting rendering across
both SH-2s (the master is mostly idle), which needs a
cache-coherence design for the shared clip/slot state.

## Layout

```
pnickies/   Pnickies conversion (docs M1-M5, tools, harness, mame, port)
pang3/      Pang! 3 conversion (docs M1-M4, tools, harness, mame, port)
```

Each game folder: `tools/` translator + packers, `harness/` host
logic verification, `mame/` coverage/probe scripts, `port/` SH-2
runtime + renderer + PWM, MD boot, sound packer, ROM builder and
verifier, `docs/` milestone reports.

## 中文說明

CPS-1 兩個小品《Pnickies》與《Pang! 3》合併為一個 32X 轉換
專案：68000 程式靜態重編譯到主 SH-2、圖形重打包到 32X
framebuffer、手把操作對應完成。**本 repo 不含遊戲資產、ROM
與 BIOS**，產出的 `.32x` 含遊戲資產、不可散布；轉換工具
由使用者以自己合法取得的 ROM 執行。

先致謝 **MANA** 的 WoF_32X：重編譯器、CPS-B-21 渲染路線與
「轉換工具分享」模式都來自前人。授權 CC BY-NC-SA 4.0，
非商業、相同方式分享。

ROM 版本限制（自備，其他版本不支援）：Pnickies 須 MAME
`pnickj` 日本版 940608（SHA-1
`6942354c3a8fc95f7dab3ee447fa379c65c5aabc`）；Pang! 3 須 MAME
`pang3` 歐版（SHA-1 `60318b6163d455a7853aa2b8c0ac1f314ee36d47`）。
另需自備 32X MARS security block（WoF_32X 的
`p1/md/icd_block.inc`，本 repo 不含）與 SH-2 工具鏈。

誠實狀態：**影像與操作已完成，但有 lag。** 兩款邏輯 60fps、
畫面正確、手把可玩；顯示更新率約 11-12fps，動作會有頓挫
（Pnickies 旁邊角色分段更新、Pang! 3 圖塊解壓快取未命中）。
聲音工具附上但未宣稱完成。Pang! 3 的 P2 移動會 crash、
EEPROM 不保存。細節見 `KNOWN_ISSUES.md` 與各 `docs/`。
