# PANG3 32X — Milestone 1: 盤點 + translator + MAME 覆蓋

日期：2026-12-13（Taipei）。ROM：reference `pang3.zip`
（2.9 MB、31 files、SHA-1 `60318b6163d455a7853aa2b8c0ac1f314ee36d47`），
**資產不散布**（`work/prg.bin`、`work/gfx.bin`、`mame/roms/pang3.zip`
皆為 自備的檔案衍生，只留在本機）。管線：pnickj/KotR translator
（複製為 `tools/x68w_pang3.py`）+ MAME 0.264 trace。

## 身分定案（先講結論）

**不是 CPS-2，也不是 QSound。是 CPS-1。** 先前的疑慮不成立，證據三條：

1. MAME 0.264 `-listfull pang3` = **"Pang! 3 (Euro 950601)"**，Mitchell 1995，
   driver `capcom/cps1.cpp`；`-listxml`（`work/pang3_listxml.xml`）：
   MC68000 @ **12 MHz**、Z80 @ 3.579545 MHz、**YM2151 + OKI MSM6295、mono**、
   384×224 @ 59.637 Hz、2P、4-way + **1 button（Shot）**。
   沒有 QSound device、沒有 CPS-2 加密 device。
2. Z80 程式自報身分：`pa3_11.11f` 開頭 `F3 ED 56` + 字串
   `"  version 5.00  /CPS1        1994  DECEMBER"`——與 KotR/pnickj 同一
   CPS-1 聲音驅動家族（pnickj 是 version 4.25）。
3. 程式 ROM 有一層**輕量保護**（這是誤判 CPS-2 的來源）：後半段
   `0x80000–0xFFFFF` 每個 word 的**低位元組**被 bit-shuffle 加密
   （MAME `init_pang3`，C-board 92631C-6 上的 MACH215 保護晶片）。
   不是 CPS-2 的 opcode 加密：高位元組明文、資料明文、公式固定無 key、
   bootleg 版（pang3b）就是未加密版。離線解密已完成並驗證（§2）。

另外兩個 Pang!3 特有點（管線要處理、KotR/pnickj 沒有的）：

- **EEPROM 93C46（64×16）**：MAME 註解「Pang 3 is the only non-QSound game
  to have an EEPROM」，映射在 CPS-B 範圍 `0x80017A`（程式裡 15 處存取）。
  遊戲設定（GAME LEVEL / DEMO SOUND / coin）存 EEPROM，**DIP switch 全部
  Unused**（DSWC 8 個 bit 皆 unused）。32X 版需要 EEPROM 模擬 + 存檔
  （SRAM 或等效），或固定預設值繞過——待 harness 階段定案。
- **圖形 4 MB**：gfx region 本身就等於整個 4 MB 卡帶（§3），這是本作
  真正的卡點，不是加密、不是聲音。

## 1. 盤點

根目錄 = parent set `pang3`（Euro 950601）完整檔案；子目錄是 clone 變體
的差異檔（merged set 形式）：

| 檔案 | 大小 | 角色 |
|---|---|---|
| `pa3e_17a.11l` | 512 KB | 68000 程式前半 → `prg.bin[0x00000–0x7FFFF]`（word-swap） |
| `pa3e_16a.10l` | 512 KB | 68000 程式後半 → `prg.bin[0x80000–0xFFFFF]`（word-swap + 低位元組解密） |
| `pa3-01m.2c`、`pa3-07m.2f` | 各 2 MB | 圖形，交錯組裝成 **4 MB gfx region**（§3） |
| `pa3_11.11f` | 128 KB | Z80 聲音程式（有效資料至 ~0x5BA7，其後 FF；version 5.00） |
| `pa3_05.10d`、`pa3_06.11d` | 各 128 KB | OKI MSM6295 樣本，合計 256 KB（幾乎全滿，非 FF） |
| `buf1 ioa1 prg1 rom1 sou1` | 5×279 B | A-board PLD |
| `cp1b1f.1f cp1b8k.8k cp1b9ka.9k` | 3×279 B | B-board PLD（B-board 94916-10，Mitchell） |
| `c632.ic1` | 279 B | C-board PLD |
| （缺）`ioc1.ic7` | 260 B | C-board PLD，自備的 set 沒有；MAME 用全零 placeholder（同 KotR/pnickj，PLD 不模擬） |

子目錄變體（不採用，僅記錄）：`pang3j/` = Japan 950511 的程式 ROM 對；
`pang3b/` = bootleg set 1（未加密程式 + 32 KB Z80）、`pang3b3/` = bootleg
set 3 的程式 ROM、`pang3b5/` = bootleg set 5（程式 + 8×512 KB 分割圖形）。
根目錄 Euro 版與 MAME listxml 的 CRC/SHA-1 **逐檔相符**（程式/圖形/Z80/
OKI/PLD 全部），是乾淨的 parent set。

程式映像結構（解密後 `prg.bin` 1 MB，SHA-1
`145300e0df8cfa0002d33721bbffa4293a529fa3`）：

- 向量表：SSP `0x00FF8290`、reset `0x624`、例外 handler `0x400–0x48C`、
  IRQ2（vec 26）= `0x20AE2`，其餘 IRQ 指向 `0x48C`。
- 程式碼分佈（translator 發現）：`0x0–0xFFFF` 161 insns（boot/例外）、
  `0x20000` 段 2,804（排程器/IRQ/EEPROM）、`0x90000–0xDFFFF` 約 11k
  （主遊戲邏輯，在加密半段內——解密正確才解得出來）。
  `0x10000`、`0x30000` 段全 FF（空洞）；`0x40000–0x8FFFF` 主要是資料表；
  最後非 FF 位元組在 `0xD8969`，尾段 ~150 KB 空白。
- 字串佐證地區版：`"This game is for use in all countries ex- Japan and
  south-east Asian countries."`、`1995.3.13`、`MITCHELL CORP. 1995`。

輸入/DIP 位址（靜態掃描 + MAME ioport 欄位）：

- `0x800000` word 讀 = IN1（P1/P2 方向 + Shot，程式 `0x20C86` 讀取）。
- `0x800018` byte 讀 = IN0（Coin 1/2、1P/2P Start、Service，程式 `0x20C4C`）。
- `0x800030` byte 寫 = CPS-A 雜項（boot 時寫 0x80/0x00，IRQ 中寫入）。
- `0x800100–0x800122`、`0x800166–0x800170` = CPS-B 視訊暫存器（boot 值
  0x9000/0x9080/0x90C0/0x9100/0x9140…，與 KotR 同族）。
- `0x80017A` = EEPROM 93C46（見上）；`0x800181/0x800189` byte 寫疑似
  EEPROM/保護相關（`0x230E2` 處），待 harness 確認。
- DIP：無實際功能（設定在 EEPROM）。

## 2. 解密與驗證（prg.bin 取得方式）

不用從 MAME dump 偷映像：`tools/build_prg.py` 從 自備的 zip 離線重建——
`pa3e_17a` word-swap 放前半、`pa3e_16a` word-swap 放後半、後半每 word
低位元組套 MAME `init_pang3` 的固定 bit-shuffle 公式
（`src&01→^04, 02→^21, 04→^01, ~08→^50, 10→^40, 20→^06, 40→^08, ~80→^88`）。

驗證：MAME 執行時 dump `:maincpu` region、word-swap 回 68000 邏輯序後，
與 `work/prg.bin` **byte-identical**。圖形同理：組裝的 `work/gfx.bin`
（4 MB，SHA-1 `c76b5fcf94afc584ee85058813e2a1ca179208e8`）與 MAME `:gfx`
region dump **byte-identical**。兩個映像都是證明過的，不是推導猜測。

## 3. 圖形總量與卡帶預算（本作卡點）

gfx 組裝：`pa3-01m.2c` 以 2-byte group、stride 8 佔 offset 0（前 1 MB）與
4（後 1 MB），`pa3-07m.2f` 佔 offset 2 與 6，合成 4,194,304 B region。

- **全打包不壓縮 = 4 MB，正好塞滿整張 4 MB 卡帶**，程式資料、SH-2 碼、
  聲音全都沒地方放。對照 pnickj gfx 2 MB（卡帶一半）、KotR 選擇打包、
  SFZCH 8 MB——Pang!3 是「剛好滿出來」的那種。
- 內容統計（16×16 tile = 128 B）：共 32,768 個，空白（全 FF）7,428 個，
  非空白 25,340 個、unique 非空白 23,699 個；最後非空白 tile 在 code
  `0x79EF`（尾段約 400 KB 近乎空白）。去重後圖形仍要 23,699×128 ≈
  **3.03 MB**，加上 prg 資料表（1 MB 映像中資料部分數百 KB）、OKI/聲音
  串流、SH-2 程式，**4 MB 內全打包不壓縮不可行**，去重也救不回來
  （還會破壞 code 直接索引與 bank 語意）。
- 可行路線（M2+ 定案，本里程碑只量化）：
  1. **SSF mapper 8 MB 卡帶**（建議）：gfx 4 MB + prg 1 MB + OKI 256 KB
     = 5.25 MB，加 SH-2 碼/聲音串流仍在 8 MB 內綽綽有餘；全打包、
     不壓縮、不選擇，KotR 破圖 item 的風險結構上不存在。代價是
     PicoDrive/SSF 相容與實機卡帶需 mapper（SFZCH 也可能走這條）。
  2. 4 MB + 圖形壓縮/串流解壓：gfx zlib-9 僅 ~1.03 MB（空白與重複多），
     技術上裝得下，但要做 tile 按需解壓快取，複雜度與破圖風險都高，
     與「全打包不壓縮」原則相悖，不建議為省 mapper 而做。
  3. 4 MB + 選擇打包：同 KotR M12–M16 的痛，且 Pang!3 每關背景圖大
     （美術館名畫關），選擇集會隨關卡膨脹，不建議。

## 4. MAME trace 覆蓋

方法同 pnickj M2：loop-condensed trace 經 FIFO 串流進 parser
（`mame/run_trace_fifo.sh` + `mame/parse_trace_fast.py`，pnickj 版 parser
在這台 VM 上太慢而寫了快速版）。輸入經 ioport 欄位脈衝
（`mame/coverage.lua`；欄位實測：Coin 1/2、1/2P Start、P1/P2 L/R/U/D +
**P1/P2 Shot**）。先做截圖 probe 確認：attract 標題畫面正常；gameplay
脈衝（coin/start 自 frame 420/540、左右移動 + Shot）成功進關
（frame 2100 截圖已在第一關、得分 1300）。

| trace | 秒數 | 指令數（condensed） | unique PC | jump target |
|---|---|---|---|---|
| attract | 15 s | 3,924,236 | 1,866 | 481 |
| gameplay 1P | 25 s | 7,095,121 | 5,899 | 1,476 |
| **merged** | — | 11,019,357 | **6,353** | 1,613 |

誠實註記：trace 速度只有 13–20%（debugger + 12 MHz + 排程器不凝縮），
所以秒數比 pnickj M2（150 s×3）短很多；覆蓋還沒閉合——後期關卡、2P、
結局、service mode 都還沒跑到。M2 需要更長/更多場景的 trace
（或 harness 跑起來後用 harness 覆蓋回饋，如 pnickj 後期做法）。

**Idle PC = `0x2091C`**（候選，證據強）：排程器掃描迴圈在
`0x208EC–0x20918`（`move #$2600,SR` / 檢查 task 表 16 槽 / `dbra`），
與 pnickj `0x9D2–0x9EE` 同一 Capcom task 系統的形狀；掃描落空後落到
`0x2091C` 檢查旗標再 `bra $208E0` 重掃。merged hot 計數 `0x2091C`
= 130,260 次（每幀多次空轉）。已設入 translator `IDLE_PC = 0x2091C`；
flow-entry yield / dispatch-entry 重掃的語意需 harness boot 時驗證
（pnickj 0x9F2 的先例：dispatch 入口執行檢查段是冪等的）。

## 5. Translator 統計

| 執行 | insns | labels | dispatch | OVERLAP | ERR |
|---|---|---|---|---|---|
| 靜態（vector seeds only） | 14,058 | 3,913 | 3,152 | 0 | 0 |
| + attract exec PC | 15,786 | 4,489 | 3,728 | 0 | 0 |
| **+ merged exec PC** | **19,341** | 5,448 | 4,757 | **0** | **0** |

（log：`work/translator_static.log` / `translator_exec.log` /
`translator_merged.log`；產物 `work/prog_single.c`、`work/prog_exec.c`。）

誠實註記兩點：

1. **靜態發現覆蓋率低**：merged exec 6,353 PC 中 6,101 個是靜態沒發現、
   靠 exec PC 強制解碼補上的。原因是主邏輯走 task 表間接跳躍
   （`jmp (A1)`，排程器 `0x20978`），pointer-table 掃描有 3,027 個
   candidate seed 被拒（資料表假陽性）。這代表**覆蓋閉合高度依賴
   trace 完整性**，比 pnickj（靜態 9,805 且乾淨）更需要長 trace +
   harness 回饋；目前 19,341 insns 只是下限。
2. successor rediscovery 拒絕 2 個 return-address seed（`0xBE7A2`、
   `0xBF3FA`，疑似 call 後接資料表，同 KotR 先例的 fail-safe 行為），
   未硬解。`bogus.txt` 目前為空，harness 階段若出現 data-range 問題再建。

規模對照：KotR M1 53,992 insns、SFZCH 43,355、pnickj 9,805→11,957。
Pang!3 目前 19,341 且還會長——中型，比 pnickj 大、比 KotR 小得多。

## 6. 對管線的影響與可行路線

- **加密：已解決，不影響管線。** 離線解密一次，之後與普通 CPS-1 相同；
  轉譯產物不含保護邏輯。公開工具若要做，只需附解密公式（MAME 公開
  資訊），使用者用自己的 ROM。
- **聲音：已解問題。** YM2151 + OKI mono、Z80 driver version 5.00，
  KotR/pnickj 的 YM2151→YM2612 6 聲道串流 + OKI PWM 路徑直接複用；
  OKI 樣本 256 KB 近乎全滿（比 pnickj 的 176 KB 有效量大），聲音預算
  要留 ~0.5 MB 量級，SSF 8 MB 下無壓力。
- **EEPROM：新工作項，小。** `0x80017A` 93C46 串列協定模擬（MAME 有
  device 可對照行為）+ 設定持久化；或 harness 先固定回傳預設值讓遊戲
  跑起來，存檔後補。注意 service mode 設定畫面會寫 EEPROM。
- **圖形/卡帶：主要決策點。** 建議 SSF 8 MB 全打包（§3 路線 1）；
  若堅持 4 MB 實體卡帶，則要接受壓縮或選擇打包的代價。
- **384→320：** playfield 滿版寬、HUD 在底部（截圖確認），左右裁切會
  切到球與牆；需要 layout 決策（同 pnickj M2 的警告，但 Pang 是單一
  滿版場地，縮放/重排比 pnickj 雙場地單純）。
- **12 MHz 68000**（同 pnickj）：SH-2 轉譯應可吸收，幀節奏待 harness 驗。
- CPS-B 暫存器值域與 KotR 同族（0x9000 系列 bank 值），renderer 複用
  機會高；layer bank 偏移待 capture 定案。

## 7. 產物清單

- `MILESTONE1.md`（本檔）
- `tools/build_prg.py`（離線解密重建 prg.bin）、`tools/x68w_pang3.py`
  （translator，IDLE_PC=0x2091C）、`tools/m68k.py`+`libdasm.so`（複製自 pnickj）
- `mame/run_mame.sh`、`mame/coverage.lua`、`mame/run_trace_fifo.sh`、
  `mame/parse_trace_fast.py`、`mame/merge_exec.py`、probe 截圖與 log
- `work/prg.bin`（1 MB 解密映像，私人）、`work/gfx.bin`（4 MB，私人）、
  `work/{attract,gameplay,merged}_{exec_pcs,hot,disp,stats}.txt`、
  `work/prog_single.c`、`work/prog_exec.c`、translator log×3、
  `work/pang3_listxml.xml`、`work/extra_seeds_vec.txt`、`work/code0.json`

## 結論

M1 通過且身分比預期好：**CPS-1 + YM2151/OKI，加密只是後半低位元組
shuffle 且已離線解掉並 byte-identical 驗證**，聲音與排程器都是管線
已解的形狀。真正的代價在圖形 4 MB——**建議以 SSF 8 MB 全打包為前提
推進**，4 MB 不壓縮全打包量化上不可行。下一步 M2：長 trace 補覆蓋
（2P/後期關卡/service）+ host harness boot（EEPROM 先固定值）+
idle PC 語意驗證。
