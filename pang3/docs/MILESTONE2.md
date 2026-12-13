# PANG3 32X — Milestone 2: host harness boot + CPS-B layout + coverage expansion

日期：2026-12-13（Taipei）。私人研究、資產不散布（ROM/映像/capture/dump
皆為 自備的檔案衍生，只留在本機）。管線：pnickj M2/M3 方法
（host harness + MAME 同幀 capture 像素對照）。

## 結論先行

**Host harness 已 boot 並跑完 attract 9,000 幀 + gameplay 6,000 幀，
cpu_bad=0、unmapped=0**，重現 MAME merged trace 的 **6,353/6,353（100%）**
PC 並多發現 3,307 個。Idle PC `0x2091C` 語意定案（catch-up tick 條件，
見 §2）。EEPROM 93C46 模擬完成且三重證明（§3）。CPS-B layout 定案，
host renderer vs MAME snapshot：**attract title 99.90%、gameplay
95.73–96.68%**（同名幀；對齊 snapshot 延遲後 97.00%，排除未解的 stale
obj 條目後 99.86%，§5）。覆蓋回饋迴圈 12 輪 + 2P 追加後 translator
**19,944 insns / 8,451 labels / 7,949 dispatch / OVERLAP 0 / ERR 0**
（M1 為 19,341；exec PC 6,353 → merged2 10,184，§6）。

## 1. 輸入位元（MAME ioport probe 定案）

`mame/input_probe.lua` + `mame/coin_probe.lua` 逐欄位脈衝讀 program space：

- `0x800001` = P1、`0x800000` = P2（IRQ `0x20C86` 讀 word、not、低位元組
  存 FF8B20、高位元組 FF8B22）；bits **R=01 L=02 D=04 U=08 Shot=10**，
  active-low（與 pnickj B1=10 同族，Pang 只有 1 button）。
- `0x800018` = IN0（IRQ `0x20C4C`）：**Coin1=01、Coin2=02、Service1=04、
  Start1=10、Start2=20、Service Mode=40**（bit6 在 IRQ 中 btst 後存
  FF8B46）。Coin1 首測延遲約 9 幀（boot 期），重測確認 bit0。
- DIP `0x80001A/1C/1E` 讀回全 FF（Unused，設定在 EEPROM，同 M1）。
- Bot 與 MAME `coverage.lua` 完全一致（coin 420 起週期 180 寬 10、
  start 540、900 後左右移動 + Shot + Up 脈衝、continue coin/start）；
  harness 以 bot(frame-1) 對齊 lua 在 frame_done 設定、下一幀生效的時序。

## 2. Idle PC 語意（與 pnickj 不同，重要）

排程器（A5=FF8000，16 tasks、stride 0x20、表在 FF8000）：

```
0x208E0 clr.b  ($20e,A5)        ; vblank flag FF820E
0x208E4 lea    ($0,A5),A0 / move.w #$f,D0
0x208EC move   #$2600,SR
0x208F0 tst.b  ($b4c,A5) / bne $20900
0x208F8 tst.b  ($b53,A5) / bne $20906
0x20900 tst.b  ($20e,A5) / bne $208e0
0x20906 move.w (A0),D1 / cmpi.w #$4,D1 / bcc $20964   ; dispatch
0x20910 move   #$2000,SR / lea ($20,A0),A0 / dbra D0,$208ec
0x2091C tst.b  ($b4c,A5) / bne $208e0                  ; IDLE_PC
0x20922 tst.b  ($b53,A5) / beq $208e0
0x20928 cmpi.b #$2,($b5a,A5) / bgt $208e0
0x20930 addq.b #1,($b5a,A5) / SR=2600 / state1 tasks timer-- -> state4
0x2095C move   #$2000,SR / bra $208e0
```

`0x2091C` 不是單純空轉出口：**FF8B4C==0 && FF8B53!=0 && (s8)FF8B5A<=2
時它立即做 catch-up timer tick**（FF8B5A 每幀由 IRQ 清零、上限 3 次；
正常情況下 IRQ 自己在 `0x20B80` tick，FF8B53 由 IRQ 尾段
`0x20CF8 sne` 依遊戲狀態/按鈕條件設定）。所以 yield 在 `0x2091C`
只在 tick 條件為假時與 spin 等價；條件為真時 harness 立即不帶 IRQ
重跑 `cpu_run()`，讓 R_ resume 執行 tick + rescan。實測：attract
catchup=0、gameplay 6,000 幀 catchup=16、2P catchup=78，上限保護
（每幀 8 次）從未觸發。Boot：reset `0x624` → 988,694 insns 到首次
idle（201 unique PCs，IPL0），IRQ2 handler `0x20AE2` 自 frame 1。

IRQ 每幀寫 CPS 暫存器（WRAM shadow）：bases FF8B8C–94 → `0x800100–108`、
palette `0x9140` 固定 → `0x80010A`、scroll `0x20BAA`（§5）、
`0x800120`=FF8B18、`0x800122` layer ctrl（FF8B2C/45/2E 計算，play 時
0x000F）、`0x800166`=FF8B30 priority、`0x80016A/C/E`=FF8B34/36/38、
`0x800170`=0x003F、`0x800030` misc（FF8AD2/AD3，coin counter/lockout
類，title/demo=0x0C、gameplay=0x00）、聲音佇列 drain `0x230CE`
（latch 對 `0x800189`/`0x800181`；attract 9,000 幀僅 12 次寫入
last=FF，demo sound 設定關；gameplay 200 次）。CPS-B multiply
`0x800142/144/146` 從未讀取（mul=0，同 pnickj）。

## 3. EEPROM 93C46（`0x80017A`）模擬 + 證明

協定（程式逆向）：word 寫 **bit7=CS、bit6=CLK、bit0=DI**，word 讀
**bit0=DO**（其餘 0，MAME 讀回 0x0001 佐證）。例程：read-all `0x238DE`、
erase+write-all `0x23936`、send 10-bit cmd `0x23AAE`、clock pulse
`0x23ADE`、wait-ready `0x239F6`（CS 高、poll DO==1）。指令：
READ `0x180|addr`、WRITE `0x140|addr`+16 data bits、ERASE `0x1C0|addr`、
EWEN `0x130`，標準 Microwire 64×16。兩個實作要點：

- **無 dummy bit**：READ 後 16 次取樣即 D15..D0（dummy=1 變體 verify
  失敗，dummy=0 通過）。
- ERASE 指令後程式多打一個 clock 才拉低 CS，addr 必須在指令解碼時
  latch，不能在 CS falling 時從 shift register 取（初版 bug：erase
  到錯誤位址，寫入圖樣 FFFF/0 交錯）。

證明三條：(1) 載入 MAME nvram（**little-endian words**，以 ROM 內
expected 表 `0x23B3C` 對照定案；BE 解讀 verify 重試 10 次後寫預設）
→ frame 11 verify 一次通過，**reads=64、writes=0**。(2) 空 EEPROM
（全 FFFF）→ 寫預設（reads=128、writes=64、erases=64、ewen=1），
寫出檔案與 MAME nvram **byte-identical**。(3) 以寫出檔案重開 →
verify 通過（reads=64、writes=0）。32X 版需 SRAM 等效持久化；
harness 只在記憶體模擬，不改 nvram 檔。

## 4. Host harness 結果

`harness/harness.c`（pnickj M2 harness 改：ROM 1 MB、gfxram
`0x900000–0x92FFFF` 真 backing、page80 shadow、WRAM、上述輸入/EEPROM/
idle 語意、`--dump-at` 幀 dump gfxram/wram/page80）。

| run | 幀數 | insns | unique PC | dispatch | catchup | cpu_bad | unmapped |
|---|---|---|---|---|---|---|---|
| attract | 9,000 | 24,412,678 | 7,408 | 56,834 | 0 | **0** | 0 |
| gameplay 1P | 6,000 | 15,079,493 | 7,250 | 36,264 | 16 | **0** | 0 |
| gameplay 2P | 6,000 | 24,142,450 | 7,477 | 41,593 | 78 | **0** | 0 |

PC 集合 vs MAME trace：attract 重現 1,866/1,866、gameplay 5,899/5,899、
**merged 6,353/6,353（100%）**，harness union 9,660（多 3,307，
來自更長幀數：attract demo 後段關卡 + gameplay 後段）。每幀 insns
約 800–4,700（gameplay 中段約 3,500–3,900），12 MHz 預算下 SH-2
餘裕大（未上機驗證）。I/O pages：read 00/02/06–0D（程式+資料）、
80、90/91/92、FF；write 80、90/91/92、FF。Gameplay 約 frame 4,200
後 insns/幀降至 827 恆定（game over 後等待畫面，bot continue 未再
進關；不影響本里程碑結論，後期關卡覆蓋仍靠 attract demo + 2P）。

## 5. CPS-B layout（像素對照定案）

方法：`mame/coverage.lua` 擴充 capture（同幀 snapshot + gfxram/wram
dump；CPS 暫存器 write-only 讀回 0/FFFF，改讀 WRAM shadow）。
注意 **MAME snapshot() 比 gfxram capture 晚約 2 幀**（連續幀 seq
capture 交叉比對證明：gfxram@2100 對 snapshot@2102 最佳），動態場景
同名幀分數是下限。Renderer：`work/host_render.py`。

| capture | MAMEcap vs snapshot | harness dump vs snapshot |
|---|---|---|
| attract f600 | 96.87% | 95.03% |
| attract f900 | 96.76% | 94.94% |
| attract f1800（title） | **99.90%** | **99.91%** |
| attract f3600（demo 關） | 87.87% | 81.42% |
| gameplay f1500 | 95.73% | 95.73% |
| gameplay f2100 | 95.77% | 95.64% |
| gameplay f3000 | 96.68% | 96.68% |
| gameplay seq f2100 對齊 @2102 | 97.00%（排除 stale obj 後 99.86%） | — |

Harness dump 與 MAMEcap 同級分數 = harness 狀態與 MAME 等價的獨立證明。
Demo 關分數低是高速動畫（大球/冰柱）+ snapshot 延遲，非 layout 錯誤
（各層單獨渲染形狀正確）。

Layout 要點（與 pnickj 同族、數值多數相同）：

- **Bases**（CPS-A `0x800100..`，offset=(reg−0x9000)<<8）：obj
  `0x9000/0x9040` 雙 buffer（off 0x0000/0x4000，gameplay 用 9040、
  attract 用 9000）、s1 `0x9080`（0x8000）、s2 `0x90C0`（0xC000）、
  s3 `0x9100`（0x10000）、palette `0x9140` IRQ 固定（0x14000）、
  other/rowscroll `0x91C0`（0x1C000，表在 0x1FE00 附近）。gfxram
  0x18000/0x20000 後未用。
- **Palette pages**（排列暴力搜尋定案）：**obj=0、s1=1、s2=2、s3=3**
  （每 page 512 entries）。Entry = brightness nibble + RGB nibbles
  （×17；play 時 brightness=F，title fade 時 A/8/0——brightness
  scaling 尚未套用，fade 幀顏色會有差）。
- **Scroll**：regx = shadow−0x40、regy = {0x100,0x300,0x700}−shadow
  （s1/s2/s3），用一幀延遲 shadow（FF8AF2/AFA/B02、FF8AF6/AFE/B06）；
  幾何 x=c·ts−(regx+64)、y=r·ts−(regy+16) 同 pnickj。Gameplay 全零
  shadow → regx=0xFFC0、regy=0x100/0x300/0x700。Title s2 shadow
  x=0x280、y=0x300（圖樣背景偏移）、s3 y=0x708。
- **Draw order / priority**：CPS-B `0x800166`（shadow FF8B30）決定
  s2/s3 前後：**0x078E（title/gameplay）= s2 後、s3、obj、s1 前**；
  **0x06CE（demo 關）= s3 後、s2、obj、s1 前**。24 種排列暴力驗證。
  程式以 preset 寫入（ori 0x12C0/0x0780/0x06C0，低 6 bits 0x0E；
  pnickj 0x12CE 對應 s3,s2,obj,s1）。欄位位元解碼未完全定案，
  renderer 以觀測值對照表實作。Layer ctrl `0x800122`=0x000F。
- **Tile 格式**：raw planar 4bpp、pen15 透明、**code 直接索引無 bank**
  （16×16 code×128、32×32 code×512、8×8 code×64 左半 row-stride 8；
  初版 stride 誤寫 4 造成 s1 邊框/HUD 全錯，修正後 gameplay
  86%→96%）。Blank codes：s1 `0xA020`、s2 `0x3800`、s3 `0x1800`。
  Attr：palette=attr&31、flipX 0x20、flipY 0x40；未見 attr&0x80。
  Tilemap index 公式同 pnickj CPS-1 慣例（s1/s2/s3 三式）。
  內容分工實例：gameplay s2=天空/神殿、s3=雕像、s1=邊框/HUD、
  obj=球/魚叉/LAST；demo 關 s3=牆面、s2=名畫。
- **Obj**：256 entries (x,y,code,attr)，screen x−64/y−16，multi-tile
  size 在 attr 高位元組（nx=低 nibble+1、ny=高 nibble+1，code 步進
  同 pnickj），disabled = attr `0xFF00` 且 x=0,y=0x100，零條目跳過。
  **未解缺口**：gameplay obj buffer 中 stale 的 title logo 條目
  35–47（code 0x4840–0x4852，兩 buffer 皆在）MAME 不顯示，原因
  未明（obj count/clip 暫存器？已排除 palette page、buffer 選擇、
  terminator、per-scanline 上限、attr priority bit）。畫出它們
  gameplay 少 2.86%，排除後對齊幀 99.86%。Renderer 預設照畫
  （不假裝知道規則），32X renderer 需再查（可能與 `0x800170`=0x3F
  或 `0x80016A/C/E` clip 有關；demo 關 FF8B34=0x7FFF）。
- **384→320**：playfield 滿版、HUD 在底部 s1（y192–224），同 M1
  警告；pnickj 的 squeeze（dest x→src x·6/5）可沿用，待 M3 定案。

## 6. 覆蓋擴充（harness 回饋迴圈）

`harness/coverage_loop.py`：跑 attract 9,000 + gameplay 6,000，
cpu_bad PC 加為 extra seed、harness 執行 PC 併入 merged2 exec 清單，
重跑 translator + rebuild，迭代至 bad=0。共 **12 輪**（attract bad
幀 1,159→9,000 完成，gameplay 第 6 輪起 6,000 幀完成），其後 2P
追加迭代。Translator 演進：

| 階段 | exec PC | insns | labels | dispatch | OVERLAP/ERR |
|---|---|---|---|---|---|
| M1 merged | 6,353 | 19,341 | 5,448 | 4,757 | 0/0 |
| M2 初跑（+harness PC+2 seeds） | 6,451 | 19,464 | 5,549 | 4,848 | 0/0 |
| 迴圈 12 輪後 | 9,290+ | 19,929 | 7,771 | 7,219 | 0/0 |
| +2P 迭代（最終） | 10,184 | 19,944 | 8,451 | 7,949 | 0/0 |

Extra seeds 累計 39 見 `work/extra_seeds_m2.txt`（向量種子 13 + bad PC
種子 26）。Successor rediscovery 仍拒絕 `0xBE7A2`/`0xBF3FA` 兩個
return-address seed（同 M1，fail-safe）。覆蓋尾巴未閉合：後期關卡
（bot 未打通）、結局、service mode（EEPROM 設定畫面）、continue/
game-over 後續路徑都可能再出現 stub；harness 迴圈方法是已驗證的
補法。靜態 insns 中未執行比例仍高（19,944 中 merged2 exec 10,184），不可當 dead code 刪。

## 7. 產物清單

- `MILESTONE2.md`（本檔）
- `harness/harness.c`、`harness/Makefile`、`harness/coverage_loop.py`、
  run log（attract9000/gameplay6000/gameplay2p6000/loop）、
  pcs/counts、dump_*（gfxram/wram/page80，私人）
- `work/host_render.py`（renderer + 比對主程式）、`work/rt.h`（複製自 pnickj）
- `work/mamecap_attract/`、`work/mamecap_gameplay/`、`work/mamecap_seq/`
  （gfxram/wram capture + cap_regs，私人）、`mame/snapshots/m2_*/`（私人）
- `mame/input_probe.lua`、`mame/coin_probe.lua`、`mame/mem_probe.lua`、
  `mame/coverage.lua`（capture 擴充）、`mame/run_mame.sh`（PANG3_LUA）
- `work/input_probe.log`、`work/coin_probe.log`、`work/mem_probe.log`、
  `work/merged2_exec_pcs.txt`、`work/extra_seeds_m2.txt`、
  `work/translator_m2.log`、`work/prog_exec.c`（最終轉譯產物，私人）

## 結論

M2 通過：harness 以 idle catch-up 語意 + EEPROM 模擬跑完 attract/
gameplay 且 cpu_bad=0，PC 覆蓋 100% 重現 MAME 並擴充至 merged2
10,184 exec PC；CPS-B layout（bases/palette pages/scroll/priority/
tile/obj）像素對照達 attract 99.90%、gameplay 95.7%+。下一步 M3：
SH-2 ROM 整合（SSF 8 MB 全打包前提，同 M1/可行性結論）、384→320
squeeze、stale obj 條目規則、brightness scaling、聲音串流掃描。
