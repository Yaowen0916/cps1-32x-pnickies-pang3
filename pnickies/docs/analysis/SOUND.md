# Pnickies (pnickj) 32X — 聲音分析：YM2151→YM2612 + OKI

日期：2026-12-13。非商業、不散布；只使用自備的
`pnickj.zip` 解出檔案（`work/pnij_17.13b` Z80、`pnij_24.12c`+
`pnij_25.13c` OKI）。方法完全沿用 KotR M6C/M7C/M8D/M11C 管線：
DynastyWars `dw/ref/sndref`（CPS-1 Z80 + ymfm YM2151 + MSM6295，
/tmp 建置）錄製暫存器串流 → drop-echo 6 聲道轉換 → KotR 串流
格式 v1 bundle。原始錄製 parse 後已刪除；產物在 `work/snd/`。

## 結論先行

- **聲音是已解問題，且比 KotR 更輕**：47 首音樂全量產出 6 聲道
  YM2612 串流 bundle **296,628 bytes**（raw；zlib 62,580 /
  lzma 50,932），OKI pack **176,156 bytes**，加 Z80 player 8 KB，
  聲音總計約 **481 KB**。與 program 256 KB + gfx 2 MB 合計約
  2.98 MB，4 MB 卡帶綽綽有餘，免 SSF、免壓縮。
- **44 個 SFX 指令全部是單一 OKI phrase**，沒有 KotR 那 9 個
  YM 合成 SFX，不需離線渲染、不需 YM 借槽；SFX 與 BGM 鼓共用
  KotR M11C 的 SH-2 PWM 4-voice 路徑即可。
- **17/47 首原版就 ≤6 聲道**，零損失；其餘 drop 幾乎全是
  match=1.0 的純 echo（延遲 0.08–0.49s）。只有 1 首（0x21）
  無純 echo、需判斷題，另 2 首（0x20/0x25）每圈有變化、loop
  點人工量測，皆已標示且可逆（改 `snd_final.py` OVERRIDES /
  MANUAL_LOOP 重跑）。
- 驗證：47 首 decode round-trip key-on 計數與 OKI 觸發數逐首
  與原曲 kept 聲道完全一致（`streams.csv` 全 True）。

## 1. 指令地圖（sndref 全掃 0x00–0xFF，5 秒/cmd）

Z80 程式 `pnij_17.13b` 64 KB，`F3 ED 56` + "version 4.25"，
有效資料至 0x8FF1，其後全 FF。Timer tick 與 KotR 相同
**4.005 ms**（reg 0x10/11/14 housekeeping 每 tick），串流格式
tick 直接相容。指令 ≥0x68 以 mod 0x68 alias（0x68–0xCF 實測
與 0x00–0x67 相同，少數 OKI 音量微差）；0xE8–0xEF 無聲；
控制指令 0xF0/0xF7 = 全停（key-off 8 聲道 + 停止，SEQ 實測），
0xF8 = 全聲道 key-off + TL 歸零再恢復（疑似 reset/mute，音樂
繼續），0xF1–0xF6/0xF9–0xFF 實測無作用。整合時比照 KotR：
F0/F7→stop，其餘先計數丟棄，fade/tempo 若遊戲有用到再查
（harness latch tap 可確認實際用到的指令子集）。

| 指令 | 內容 | 數量 |
|---|---|---|
| 0x00 | 無聲 | 1 |
| 0x01–0x03 | YM jingle（4 聲道，0.87–1.07s，無 OKI） | 3 |
| 0x04–0x17 | OKI 語音/SFX：phrase 12–22 成對（同 phrase、不同 OKI voice，疑 P1/P2 側），0x16/17 = phrase 21/22 | 20 |
| 0x18–0x1F | 無聲 | 8 |
| **0x20–0x4B** | **BGM**（8 聲道 YM + OKI 鼓 phrase 1–11；含 jingle 型 0x3E/3F/40/46/47/48/4A/4B） | **44** |
| 0x4C–0x4F | 無聲 | 4 |
| 0x50–0x67 | OKI SFX：phrase 29–52 逐一對應 | 24 |
| 0x68–0xCF | mod 0x68 alias | — |
| 0xF0/0xF7 | 全停；0xF8 疑似 reset | — |

BGM 44 首比 KotR 30 首多（對戰關卡曲 + 速度/危險變體：
0x2E/2F/30、0x34/35/36 等同曲不同 loop 長度 8.97/7.45/6.41s
與 15.40/13.84/6.41s，是連鎖加速變體），但多數 loop 短
（5.9–46.2s），總量仍小於 KotR 的 347 KB。

## 2. BGM 轉換結果（47 首 = 0x01–03 + 0x20–4B）

錄製 200 秒/首，loop 偵測（音符序列，match ≥0.999）+
echo 辨識（pitch 序列對齊，含 KF detune）+ KotR M6 §4 映射
（operator 重排、KC/KF→F-number、DT2 近似、LFO 固定近似
0x22=0x0B）。全曲目統計：RL pan 全部置中（687 次寫入全
RL=11，無立體聲可丟、也可用 YM2612 pan 補寬度）、DT2 非零
寫入僅 51 次、noise 從未啟用、LFO 寫入 972 次（38 種值，
逐曲校準未做，同 KotR）、音樂寫入平均 220/秒（Z80 綽綽
有餘）、OKI 鼓觸發共 16,785 次（串流段內）。

- 型態：loop 31 首、intro+loop 5 首（0x20/23/25/41/49）、
  jingle 11 首。Loop 5.90–55.38s；最長 intro 0x25 的 77.0s。
- 聲道：17 首 active ≤6 全保留；10 首 drop 1 個 echo；
  20 首 drop 2 個。被 drop 的 50 個聲道中 44 個是 match=1.0
  純 echo，餘為 unison/partial/octave（0x3C/40/45）與下述
  判斷題。Echo 位置遍布 ch0–ch7，不能固定丟 ch6/7（同 KotR）。
- 判斷題（建議 試聽後可改，改 OVERRIDES 重跑即可）：
  - **0x21**（38.5s loop）：無純 echo。現行 drop ch6（ch5 的
    partial echo，match .51、延遲 0.35s、TL27 較小聲）+
    ch7（ch5 的 partial octave，match .41）。替代是 drop
    ch2（和聲 +3 半音、TL33 最小聲，但唯一音高消失）。
  - 0x3F（2.1s 和弦 jingle，6 音/聲道）：drop 最小聲對
    ch4/5（TL35 vs 22/27）。
  - 0x40：drop ch5（ch4 partial，dt 0.03）+ ch3（ch4 octave
    match .67）；替代 drop ch6（TL43 最小聲但音高唯一）。
- 每圈變化（串流存 intro+1 圈，變化遺失，已標示）：
  - **0x20**：intro 一圈 55.40s 後 loop 55.38s，ch0 每圈
    交替 2 個音（seg 比較 match .995）。
  - **0x25**：intro 兩圈 76.99s 後 loop 38.50s，ch1 每圈
    約 29/185 音不同（match .922）；原版即 6 聲道、無 drop。
- 體積：raw 總計 295,116 B；bundle（含 32 B/首索引）
  **296,628 B**，SHA-1 `64f29b9601922088a9c3f97e8ead83a9b1f0d858`。
  最大單首 0x25 的 21,279 B（intro 長）。

逐首表：`work/snd/streams.csv` / `streams.json`（cmd、型態、
intro/loop 秒數、active/drop 聲道與理由、raw/zlib、loop
offset/tick、round-trip 驗證）。串流檔 `work/snd/streams/
cmdXX.bin` ×47，bundle `work/snd/pnickj_bgm6.bin`（magic
`P7BG`，索引格式同 KotR `K7BG`：cmd/kept_mask/drop_mask/
offset/length/loop_offset/loop_tick/total_ticks）。

## 3. OKI 資產清單

OKI ROM = `pnij_24.12c` + `pnij_25.13c`（順序以 phrase 表
驗證：反序 0 個有效 phrase）。Phrase 表 128 項、**52 個有效**
（id 1–52 連續），樣本無重疊無間隙連續鋪滿 0x400–0x2B01B，
**175,132 bytes** ADPCM（7,576 Hz 下合計約 46.2 秒；單
phrase 130–13,496 B / 0.03–3.56s）。逐 phrase 表：
`work/snd/oki_phrase_index.csv`（僅 metadata）。

- phrase 1–11：BGM 鼓組（全曲目觸發，chan/vol 組合與 stop
  mask 語意同 KotR，串流已含 stop 事件）。
- phrase 12–22：指令 0x04–0x17 語音（成對 voice）。
- phrase 23–28：6 個 130 B 短 phrase，BGM/SFX 掃描皆未用
  （共 780 B，保留原佈局不值得挖掉）。
- phrase 29–52：指令 0x50–0x67 SFX。
- SFX 表：`work/snd/sfx_tab.csv`（44 cmd → phrase/chanvol/
  voice mask/vol；驅動每 cmd 送兩次觸發，busy-ignore 吸收
  第二次，同 KotR）。無 loop-retrigger 型 SFX（5 秒掃描
  每 cmd 僅開頭觸發；若遊戲靠重送指令做連鎖音效，路由層
  直接轉發即可）。
- 打包建議（同 KotR M7C §4/M11C）：原佈局整段搬
  （表 1,024 B + 資料 175,132 B = **176,156 B**），不重排；
  SH-2 PWM 4-voice ADPCM 混音（M11C `pwm_oki.c` 直接複用），
  busy-ignore 語意、stop mask、chan/vol 解碼皆相同。
  **不需** KotR 的 YM-SFX 離線渲染 phrase 尾巴。

## 4. ROM 整合路徑（供整合任務）

1. **Z80 player**：KotR M8D/M10 播放器（Timer A tick 4.005ms、
   wait-debt、bank window 串流、SH-2→COMM→68000→Z80 mailbox）
   直接複用；索引改 47 首、cmd 路由改本作地圖：
   0x01–03/0x20–4B→BGM 串流，0x04–17/0x50–67→PWM SFX 表，
   0xF0/0xF7→stop，≥0x68 先 mod 0x68 正規化（或以 harness
   latch 實測確認遊戲實際送的範圍）。
2. **Spread**：KotR `m8_spread` 對 47 首實測 44 首通過
   （≤56 寫入/tick、等價驗證全過），spread 後總量 291,322 B。
   例外：0x27 max 61 寫入/tick（overflow 5）、0x29 max 57
   （overflow 1）——cap 56 是 KotR 保守預算（理論約 89），
   61 應仍在 Z80 能力內，整合時以 MAME/實機量測為準；
   0x20 spread 等價驗證不過（ch0 每圈交替音與 loop flush
   快照衝突），可用未 spread 版（wait-debt 消化 burst，
   max 181 寫入/tick）或接受差異。
3. **電平**：未做試聽校準。KotR 經驗 FM gain 不動、PWM gain
   配平 -2.5 dB 起步；本作 OKI 語音佔比高，整合後以
   試聽定案。需要時可用 sndref + KotR `m7_wav.py`
   法產原版/6ch 對照 WAV（0x21 判斷題優先）。
4. **未驗證**：實機/模擬器整機播放、LFO 逐曲校準、包絡
   時鐘比（沿用 KotR/DW 先例）、0xF8 語意、遊戲實際指令
   子集與 fade 使用（待 harness latch tap）、0x21/0x40
   drop 聽感、PWM 電平。

## 5. 產物清單（`work/snd/`）

| 檔案 | 內容 |
|---|---|
| `pnickj_bgm6.bin` | 47 首 bundle+索引，296,628 B |
| `streams/cmdXX.bin` ×47 | 逐首 6ch 串流（格式 v1 同 KotR） |
| `streams.csv` / `streams.json` | 逐首表 + 總結（驗證全 True） |
| `sfx_tab.csv` | 44 SFX cmd → phrase/chanvol |
| `oki_phrase_index.csv` | 52 phrase metadata（無樣本） |
| `snd_final.py` | 轉換主程式（OVERRIDES/MANUAL_LOOP 在此） |
| `snd_lib.py` / `snd_build.py` / `m6_convert.py` | KotR m7_lib/m7_build/m6_convert 適配版 |

重建：需 sndref（DynastyWars `dw/ref/sndref.cpp` + ymfm，
ROMDIR 放 z80.bin=`pnij_17.13b`、oki.bin=24+25 連接）逐首
錄 200 秒至 `/tmp/pnick-snd/long/`（`PNICK_REC` 可改），
再跑 `python3 snd_final.py`。
