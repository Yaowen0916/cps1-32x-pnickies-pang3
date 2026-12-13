# Pang! 3 32X — 聲音分析：YM2151→YM2612 + OKI（worker D）

日期：2026-12-13。非商業、不散布；只使用自備的
`pang3.zip`（Z80 `pa3_11.11f`、OKI `pa3_05.10d`+`pa3_06.11d`）。
方法沿用 KotR M6C/M7C/M8D/M11C、pnickj SOUND 管線：DynastyWars
`dw/ref/sndref`（CPS-1 Z80 + ymfm YM2151 + MSM6295，/tmp 建置）
全掃 + 長錄 → drop-echo 6 聲道轉換 → spread。原始錄製在 /tmp、
parse 後刪除；產物在 `work/snd/`。

## 結論先行

- **17 首音樂**（0x01–06/08/09/0A/0C/0D/10–15）全量產出 6 聲道
  YM2612 串流：bundle `pang3_bgm6.bin`（magic `P3BG`）**267,536 B**，
  SHA-1 `97ca8255c533239e78e9dfdf7cf1605e1afa7fc8`；spread 後 blob
  `bgm_streams.bin` **263,802 B**，SHA-1
  `9d78c550ca33b291b769b0218d4b15ae23051516`。落在可行性估算
  200–350 KB 內。
- **OKI pack `oki_pack.bin` 306,014 B**，SHA-1
  `b17ce6e348cc89d379accc432f1205d7c86ca82b`：街機原佈局 262,144 B
  + 18 個 YM 合成 SFX 離線渲染 phrase 84–101（43,870 B）。
  **pack 超過 256 KB**，appended entry 是 24-bit 位址，PWM player
  不可對這些 phrase 做 `&0x3FFFF`（見 §3）。
- 聲音總計約 **570 KB**（BGM blob 264 KB + OKI pack 306 KB）+
  Z80 player 8 KB；SSF/CD 方案下不是瓶頸。
- **兩個與 pnickj/KotR 不同的關鍵點**：
  1. **tick = 2.0025 ms，是 KotR/pnickj 4.005 ms 的一半**
     （Timer B CLKB=0xF9 實測）。串流以原生 tick 編碼，
     **Z80 player 的 timer 必須減半**，否則音樂半速。
  2. OKI chan/vol byte 可有 bit7（voice 3，如 `0x83`）：
     pnickj `snd_lib` 的 bit-test parse 在本作會錯位，
     本作副本已改 state machine。

## 1. 指令地圖（sndref 全掃 0x00–0xFF，6 秒/cmd + SEQ 疊 BGM 驗證）

Z80 程式自報 `version 5.00 /CPS1 1994 DECEMBER`，有效資料至
`0x5BA7`。Timer tick 實測：reg 0x14 housekeeping 間隔
**2.002 ms**（CLKB=0xF9，1024×7/3579545=2.0025 ms）。
SEQ 實測（BGM 0x01 播放中送入）：F0/F7 全停、F8 fade-in、
F9 fade-out、FA 加速，其餘控制/空洞指令對 BGM 無作用。

| 指令 | 內容 | 數量 |
|---|---|---|
| **0x01–06, 08, 09, 0A, 0C, 0D, 10–15** | **BGM/jingle**（8 聲道 YM + OKI 鼓；0x08/0x15 無 OKI 鼓；0x0D 是 3.1s jingle、0x06 是 19.3s 長 jingle） | **17** |
| 0x00, 07, 0B, 0E, 0F, 16–2F | 無聲空洞（SEQ 驗證對 BGM 無作用） | 31 |
| 0x30–34, 3C, 3D, 3F, 40, 44, 54–5B | **YM 合成 SFX**（ch0/5/6/7 或 0/6/7，0.3–1.4s；54–5B 是音高階梯）→ 渲染成 phrase 84–101 | 18 |
| 0x36–87 其餘 | OKI SFX：57 個單一 phrase 觸發 + 3 個多重觸發序列（5C×4、6E×2、7E×6，含 stop mask，15 秒實測不 loop） | 60 |
| 0x35, 3A, 53, 5D–60, 68, 7F, 84 | 無聲空洞（68/7F/84 對應 OKI phrase 50/73/78 本身是 hole） | 10 |
| 0x88–0xEF | 多數無聲，少數是 OKI SFX 的垃圾 alias（不同 voice，如 A6=36、BF=4F、C7–CA≈77–7A 換 voice）；**路由 drop+count，待 harness latch tap 確認遊戲不送** | — |
| 0xF0 / 0xF7 | 全停（8 聲道 key-off + TL 靜音 + OKI stop） | — |
| 0xF8 | fade-in：TL 先跳到近靜音再約 2 秒 ramp 回正常 | — |
| 0xF9 | fade-out：TL 約 2 秒 ramp 到靜音並保持；新 BGM 重置 | — |
| 0xFA | tempo ×2.69（音序同序壓縮，長程量測 ratio 2.69）；新 BGM 重置；重送不疊加 | — |
| 0xF1–F6, FB–FF | 無作用（SEQ 實測） | — |

完整逐 cmd 路由表：`work/snd/routing.csv`（256 列：
bgm_stream 17 / pwm_sfx 78 / stop_all 2 / fade_in 1 / fade_out 1 /
tempo_up 1 / drop_count 156）。

YM SFX 疊 BGM 時原版是偷 FM ch5/6/7（BGM 繼續），所以比照
KotR M11C 離線渲染進 OKI pack、走 PWM，不借 YM 槽、不中斷 BGM 串流。

## 2. BGM 轉換結果（17 首，240 秒/首長錄）

Loop 偵測（match ≥0.999）+ echo 辨識 + KotR M6 映射。
型態：loop 10 首、intro+loop 5 首（08/0C/13 + 人工量測的
04/05，見下）、jingle 2 首（06/0D）。Loop 6.15–40.03s；
最長 intro 0x0C 的 41.74s。0x01/0x02 是同曲變體
（loop 同為 6.152s，intro 0.21/0.40s）。

- **聲道**：16 首 8 聲道 drop 2、0x11 是 7 聲道 drop 1。
  被 drop 的 33 個聲道中 30 個是 match=1.0 純 echo
  （延遲 0.098–0.274s）或 octave（0x03/04/05/10/14 的 ch6），
  例外：0x06 ch4 echo match=0.986、0x14 ch5/ch6 match=0.98。
  **沒有 pnickj 0x21 那種無純 echo 的判斷題**，只有一個
  安排判斷：0x0C 的 ch1 只在 41.7s intro 出現（199 音、
  TL37 最小聲、無 echo 關係），drop 它保留 ch5 的 intro 線
  （TL27）；改 `snd_final.py` OVERRIDES 可逆。
- **04/05 人工 loop**：intro = 1 個 period，ch4（04 另加 ch7）
  是 intro riff，之後 exact loop；strict 偵測漏掉，
  MANUAL_LOOP 量測 intro/period = 26.240/26.209s（04）、
  20.698/20.666s（05），loop 段逐音 match=1.0。
- 全曲目統計：RL pan 全部置中（4,613 次寫入全 RL=11）、
  noise 從未啟用、reg<0x20 只有 key-on/timer（LFO 未程式化，
  轉換沿用固定近似 0x22=0x0B）、DT2 非零寫入 12,882 次
  （m6 dt2_approx 以 MUL 調整近似，同 KotR）、OKI 鼓觸發
  串流段內共 1,842 次、鼓 chan/vol 以 0x11/0x21 為主
  （voice 0/1），stop mask 以 0x08/0x10 為主。
- 體積：raw 總計 266,984 B；bundle（含 32 B/首索引）267,536 B；
  最大單首 0x05 的 59,452 B（intro+loop 共 41.4s）。
  zlib 53,048 / lzma 44,128（僅記錄，不壓縮）。
- 驗證：17 首 decode round-trip key-on 計數與 OKI 觸發數
  逐首與原曲 kept 聲道完全一致（`streams.csv` 全 True）。

逐首表：`work/snd/streams.csv` / `streams.json`；串流檔
`work/snd/streams/cmdXX.bin` ×17；bundle 索引格式同 KotR
（cmd/kept_mask/drop_mask/offset/length/loop_offset/loop_tick/
total_ticks），**tick 單位是 2.0025 ms**。

### Spread（unspread 例外檢查）

KotR `m8_spread`，cap 減半為 **28 writes/tick**
（= KotR 56 writes/4.005ms 的保守等價；Z80 理論預算約
44 writes/2ms tick = 7,168 cycles/約 160）。
**17 首全數通過 equivalence verify、全數 ship spread，
無 unspread 例外**：raw flush burst 108–183 writes/tick →
spread 後 max load 31–59。超出保守 cap 的程度：
09/0A/10/11/14/15 有 overflow>0（5–31 個 movable write
超出 cap 的 tick），最差 0x14/0x15 peak 59/58 writes/tick
（約 1.3 tick 的工作量，player wait-debt 吸收）。
spread blob 263,802 B，逐首 offset/loop 在
`work/snd/spread_manifest.json`。

## 3. OKI 資產清單

OKI ROM = `pa3_05.10d` + `pa3_06.11d`（順序以 phrase 表驗證）。
Phrase 表 128 項、**76 個有效**（id 1–83，hole =
8/12/20/42/50/73/78），樣本無重疊無間隙連續鋪滿
`0x400–0x3FF51`，**260,946 B** ADPCM（7,576 Hz 下約 68.9 秒；
單 phrase 656–9,189 B / 0.17–2.43s），byte6/7 全零。
逐 phrase 表：`work/snd/oki_phrase_index.csv`（僅 metadata）。

- phrase 1–7, 10, 13–15, 17–19：BGM 鼓組（14 個，長錄實測觸發）。
- SFX 指令觸發的 phrase 與 BGM 鼓組**無重疊**（語音/SFX 佔
  21–83 大部分）；phrase 9/11/16 有效但全掃+長錄皆未用
  （共 7,389 B，保留原佈局）。
- SFX 表：`work/snd/sfx_tab.csv`（78 cmd、95 列含多重觸發
  序列與 stop mask、delay_ms）。無 loop-retrigger 型 SFX。
- **pack**：原佈局整段搬（262,144 B）+ YM SFX phrase 84–101
  （18 個，0.35–1.40s，合計 43,870 B，entry byte6=1 標
  force-steal voice2、chanvol 0x20）= **306,014 B**。
  ⚠️ appended phrase 位址 ≥0x40000，entry 是完整 24-bit；
  SH-2 PWM player（KotR M11C `pwm_oki.c`）若以 `&0x3FFFF`
  讀表會 wrap——整合時需改 19-bit 位址或以 byte6 旗標分流。
  原佈局區與 ROM 的差異僅 phrase 84–101 的表 entry（124 B）。

## 4. ROM 整合路徑（供整合任務）

1. **Z80 player**：KotR M8D/M10 播放器複用，但
   **timer tick 改 2.0025 ms**（原 4.005 ms 的一半）；
   索引改 17 首（`spread_manifest.json` 的 blob offset/loop），
   cmd 路由照 `routing.csv`：BGM 17 首 → 串流、
   SFX 78 cmd → PWM 序列表（多重觸發以 delay_ms 排程、
   stop mask 照送）、F0/F7 → stop、F8/F9/FA 先 drop+count
   （fade/tempo 支援與否待 latch tap 確認遊戲實際使用頻率；
   若要用，fade 是 TL offset ramp 約 2 秒、tempo 是 ×2.69，
   串流格式 0xCC–0xFF 保留碼可擴充）、其餘 drop+count。
2. **PWM**：KotR M11C 4-voice ADPCM 混音複用；注意
   (a) pack 19-bit 位址（§3 警告）、(b) busy-ignore 語意、
   stop mask、chan/vol 解碼相同，voice 3（chanvol bit7）
   本作常用、不可假設 voice ≤2。
3. **電平**：未做試聽校準。KotR 經驗 FM gain 不動、PWM gain
   配平 -2.5 dB 起步；本作語音佔比高，整合後以 試聽定案。
4. **未驗證**：實機/模擬器整機播放、0x0C drop 判斷聽感、
   DT2 近似聽感、fade/tempo 實際使用（待 harness latch tap）、
   ≥0x88 alias 是否真不被遊戲送出、PWM 電平、player 在
   2ms tick 下 worst burst（59 writes）的實際 debt 行為。

## 5. 產物清單（`work/snd/`）

| 檔案 | 內容 |
|---|---|
| `pang3_bgm6.bin` | 17 首 bundle+索引，267,536 B，magic `P3BG` |
| `bgm_streams.bin` | spread 後 blob，263,802 B |
| `spread_manifest.json` | 逐首 blob offset/loop/max_load/overflow |
| `streams/cmdXX.bin` ×17 | 逐首 6ch 串流（格式 v1，tick 2.0025ms） |
| `streams.csv` / `streams.json` | 逐首表 + 總結（驗證全 True） |
| `oki_pack.bin` | OKI pack 306,014 B（原佈局 + phrase 84–101） |
| `sfx_tab.csv` | 78 SFX cmd → phrase/chanvol/delay 序列 |
| `oki_phrase_index.csv` | 101 phrase metadata（無樣本） |
| `routing.csv` | 256 cmd 路由表 |
| `snd_final.py` / `snd_lib.py` / `snd_build.py` / `m6_convert.py` | 轉換管線（OVERRIDES/MANUAL_LOOP 在 snd_final） |
| `snd_spread.py` / `mkoki.py` / `snd_tables.py` | spread / OKI pack / 表格產出 |

重建：sndref（DynastyWars `dw/ref/sndref.cpp` + ymfm，ROMDIR 放
z80.bin=`pa3_11.11f` 前 32 KB + 0xFF 補至 64 KB、
oki.bin=05+06 連接）全掃 6 秒/cmd 至 `/tmp/pang3-snd/scan/`、
BGM 17 首錄 240 秒至 `/tmp/pang3-snd/long/`，再依序跑
`snd_final.py`、`snd_spread.py`、`mkoki.py`、`snd_tables.py`。
