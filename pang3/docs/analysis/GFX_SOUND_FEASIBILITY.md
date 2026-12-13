# Pang! 3 32X — 圖形 + 聲音可行性（worker B）

日期：2026-12-13。非商業、不散布；只使用自備的
`pang3.zip (your own copy)`（SHA-1
`60318b6163d455a7853aa2b8c0ac1f314ee36d47`，分析後未修改）。
本檔只記錄數字與結論，不含任何遊戲資產；組裝影像只在記憶體中
計算統計，未落地保存。參考：pnickj `analysis/GFX_PACK.md`、
`analysis/SOUND.md`、`MILESTONE3.md`，KotR `M17_RATIONALE.md`。

## 結論先行

1. **不是 CPS-2，沒有 QSound，沒有 CPS-2 加密。** Pang! 3
   （Buster Buddies，Mitchell 1995）是 **CPS-1**：MAME driver 在
   `cps1.c`，machine config 是 `cps1_12MHz` 衍生 + EEPROM
   （driver 註解：「Pang 3 is the only non-QSound game to have an
   EEPROM」），B-Board 為 Mitchell 94916-10。Z80 程式開頭自報
   `version 5.00 /CPS1 1994 DECEMBER`（pnickj 是 version 4.25，
   同一 driver 家族）。聲音 = 標準 CPS-1 A-Board：Z80 @3.579 MHz
   + **YM2151 FM（音樂是 FM 合成，不是 sample-based）** +
   **OKI MSM6295 ADPCM**。所以聲音路線與 pnickj/KotR 完全相同：
   YM2151→YM2612 drop-echo 6 聲道串流 + OKI phrase 轉 SH-2 PWM
   4-voice，Z80 player 沿用。QSound 的 sample 轉 PWM、DSP 混音
   問題**不存在**。
2. **圖形是唯一的硬問題：全打包 4 MB，本身就塞滿 4 MB 卡帶。**
   gfx region `0x400000` = 4,194,304 B，packed4 同大小。加上
   OKI 256 KB、BGM 串流、1 MB 主程式的轉譯碼與資料表、SH-2/MD
   程式，總量約 5.5–6.5 MB 級距（估算，見 §3）。**4 MB 卡帶
   全打包不壓縮不可能**；依 KotR M17 定案（先選容量方案、不要
   選擇性打包），走 **SSF 擴容（PicoDrive）或 CD 32X ISO**，
   全打包不取捨。去重/截尾/壓縮的數字在 §3，都不足以或不值得
   救回 4 MB。
3. 圖形格式與 CPS-1 通用格式相同（4bpp planar、pen 15 透明、
   16×16/32×32/8×8 tile），renderer 契約可直接沿用 pnickj M3；
   未定的是本作 CPS-B 各層 bank 偏移與 palette page，待
   capture 以 MAME snapshot 像素對照定案（全打包下不影響打包）。

## 1. ROM 盤點（zip 是 merged set）

zip 內 31 檔、未壓縮總計 12,487,398 B，含 parent `pang3`
（Euro）與 clone `pang3j`/`pang3b`/`pang3b3`/`pang3b5` 的程式
變體（子目錄）。圖形與聲音各版本共用。Parent set 組成：

| 項目 | 檔案 | 大小 | 備註 |
|---|---|---|---|
| 68000 程式 | `pa3e_16a.10l` + `pa3e_17a.11l` | 512 KB ×2 = 1,048,576 B | pnickj 程式只有 256 KB，本作 4 倍 |
| 圖形 | `pa3-01m.2c` + `pa3-07m.2f` | 2 MB ×2 = 4,194,304 B | mask ROM，見 §2 交錯 |
| Z80 程式 | `pa3_11.11f` | 檔案 131,072 B，MAME 只載入 32 KB | 有效資料至 `0x5BA7`（約 23.5 KB），`0x8000` 後全 `0xFF` |
| OKI 樣本 | `pa3_05.10d` + `pa3_06.11d` | 128 KB ×2 = 262,144 B | region `0x40000`，幾乎全滿（§4） |
| PLD | `buf1`/`ioa1`/`prg1`/`rom1`/`sou1`/`c632.ic1`/`cp1b1f.1f`/`cp1b8k.8k`/`cp1b9ka.9k` | 279 B ×9 | A/B/C-board PLD，不入卡帶 |

Parent 總計 5,638,607 B。圖形/Z80/OKI 六檔的 SHA-1 與 MAME
`cps1.c` pang3 系列定義逐一相符（如 `pa3-01m.2c`
`fa491874…`、`pa3_05.10d` `999465e4…`、`pa3_11.11f`
`cb1423a2…` CRC），set 身分無疑。

保護面（worker A 範圍，僅註記）：不是 CPS-2 式加密；MAME
`pang3` init 只對程式上半部（`0x80000–0x100000`）低位元組做
Mitchell 保護變換，另有 EEPROM（設定保存）。zip 內另有
bootleg `pang3b`（未加密程式）可作對照。

## 2. 圖形：組裝、格式、統計

### 組裝順序（MAME ROM 定義）

與 pnickj（16×128 KB byte 交錯）不同，本作是兩顆 2 MB mask
ROM 的 **word 交錯**：`ROM_GROUPWORD | ROM_SKIP(6)`，每檔分
兩半（各 1 MB）填入 8-byte group 的 word slot：

| 檔案 | 前半 1 MB → slot | 後半 1 MB → slot |
|---|---|---|
| `pa3-01m.2c` | bytes 0–1 | bytes 4–5 |
| `pa3-07m.2f` | bytes 2–3 | bytes 6–7 |

即 `gfx[8i + slot] = file_half[2i …]`。組裝影像
**4,194,304 B，SHA-1 `c76b5fcf94afc584ee85058813e2a1ca179208e8`**；
packed4 版（同 offset、每 group 8 pen 預解碼成 4 byte，格式
同 pnickj GFX_PACK §3）同為 4,194,304 B，SHA-1
`3bec18183f82f9b9bd03080738c80e5d84d7b48c`。卡帶只放一份，
建議 packed4。

驗證強度要誠實：pnickj 的組裝有 MAME `:gfx` region dump
byte-identical 證明；本作**尚未做 MAME dump 對照**，目前證據
是 (a) 輸入檔 SHA-1 與 MAME 定義相符、(b) 依 MAME 定義交錯、
(c) 像素連貫性 heq 0.764 / veq 0.674，與 pnickj 正確順序的
0.739/0.664 同級。正式打包前應補 MAME dump hash 對照（方法同
pnickj GFX_PACK §2）。

### 格式（與 CPS-1 通用，CPS-2 差異不適用）

- 4-byte group = 水平 8 像素，byte k = bitplane k，pen bit k =
  `(byte_k >> (7-j)) & 1`，**pen 15 = 透明**（佔全部像素
  63.3%，pnickj 為 63.6%，同級）。
- 16×16 tile = 128 B，全區 **32,768 個**（code `0x0000–0x7FFF`
  若 bank base 為 0）；32×32 = 512 B，共 8,192 個；8×8 為
  64 B 單位取左半（pnickj M3 已證的 CPS-1 慣例，本作待
  capture 確認）。
- 若真是 CPS-2，圖形雖同為 4bpp planar tile 家族，但 ROM
  規模、加密與 QSound 會是另一條路線；本作是 CPS-1，以上
  皆不適用，KotR/pnickj 的 CPS-B layout、attr 語意
  （palette `attr&31`、flipX `0x20`、flipY `0x40`）、palette
  page 分配方法可直接沿用，只需重新量測本作的 bank 偏移。

### 內容統計

| 指標 | 數字 |
|---|---|
| 16×16 tile | 32,768 個；空白（全 `0xFF`）7,428（22.7%）；非空白 25,340 |
| unique 非空白 16×16 | 23,699（去重後 3,033,472 B + 64 KB 索引） |
| 32×32 tile | 8,192 個；空白 1,470；unique 非空白 6,618 |
| 最後非空白 16×16 code | `0x79EF`，資料至 `0x3CF800`（尾截省 198,656 B） |
| `0xFF` 位元組佔比 | 63.4% |
| zlib-9 壓縮後 | 1,029,619 B（僅記錄，見 §3 取捨） |

密度分佈（256 KB chunk 的非空白 16×16 數 /2,048）：多數
chunk 在 1,270–2,048 之間近乎全滿（`0x100000`、`0x1C0000`、
`0x200000` 三個 chunk ≥2,047/2,048）；只有 `0x180000`
（550）、`0x240000`（779）、尾段 `0x3C0000`（180）較疏。
這與遊戲內容相符：50 關名畫背景 + 大型角色，圖形是真的
塞滿 4 MB，不是 padding 灌水（對照 pnickj 2 MB 中空白 tile
佔 39.6%、尾段整段空白）。

## 3. 容量結論：4 MB 不可能，SSF / CD 全打包

| 項目 | 大小 | 性質 |
|---|---|---|
| gfx packed4 全打包 | 4,194,304 B | 實測，= 4 MB 卡帶 100% |
| OKI pack（表+樣本） | 262,144 B | 實測（可截至 261,970 B，省 174 B，無意義） |
| BGM 6 聲道串流 bundle | 約 200–350 KB | **估算**：pnickj 47 首 296,628 B、KotR 約 347 KB；本作 Z80 有效資料 23.5 KB 小於 pnickj 的約 36 KB，待 sndref 掃描定案 |
| 68000 程式資料表 + 轉譯碼 | 未知，1 MB 原程式的量級 | worker A 範圍；pnickj 256 KB 程式 → 約 380 KB 轉譯碼，本作只會更大 |
| SH-2/MD 程式 + Z80 player | 約 50–100 KB | 依 pnickj M3 佈局估算 |

光是 gfx + OKI + BGM 下限就約 4.66 MB，**超過 4 MB 卡帶
約 0.5 MB，還沒算程式**。總量估 5.5–6.5 MB。

救回 4 MB 的選項與否決理由：

- **選擇性打包**：KotR M1–M16 的教訓（破圖 item、主角消失、
  spr_miss 1,109），M17 已定案不再走。且本作非空白 tile
  25,340 個、密度均勻，沒有 pnickj 那種整段空白可切。
- **去重**：23,699 unique → 3.03 MB + 索引 64 KB = 約
  3.10 MB，仍加 OKI/BGM/程式後超 4 MB，且破壞 code 直接
  索引與 bank 語意（renderer 每 tile 多一層查表）。不足。
- **尾截**：只省 198,656 B。不足。
- **壓縮**：zlib 可到約 1.03 MB，數字上夠，但 SH-2 端需
  逐 tile/逐場景解壓（SDRAM 256 KB 放不下全圖），等於把
  選擇性打包的複雜度換個形式重做；pnickj/SFZCH 經驗對
  已定「全打包、不壓縮」，M17 教訓亦是先選容量方案。
  不建議，僅記錄數字供改主意時參考。

**建議：SSF 擴容全打包先行（PicoDrive 實測環境），正式版
可走 CD 32X ISO（沿用 WoF_32X Mega-CD 載入經驗）**，與
KotR M17 / SFZCH 同一方案。SSF 在 32X 下的實際上限與
bank 切換時序需在整合前以最小 ROM 驗證（未驗證，勿當已證）；
預算量級約 6 MB，遠低於 SFZCH 的 8 MB 圖形，風險較低。

## 4. 聲音：YM2151 + OKI，pnickj 路線直接沿用

### 構成（實測）

- **Z80 程式** `pa3_11.11f`：載入 32 KB，有效至 `0x5BA7`
  （約 23.5 KB），開頭 `F3 ED 56` + `version 5.00 /CPS1
  1994 DECEMBER`。pnickj 是 version 4.25、有效至 `0x8FF1`；
  同 driver 家族、版本較新，指令地圖與 tick 需重新掃描
  量測（pnickj tick 4.005 ms，本作**未量測**，不可直接假設）。
- **音樂 = YM2151 FM**（8 聲道），不是 sample-based；
  轉換法同 KotR M6 / pnickj SOUND：sndref 錄暫存器串流 →
  echo 辨識 → drop-echo 6 聲道 YM2612 串流。曲數/loop/echo
  型態待掃描，本檔不猜。
- **OKI MSM6295 樣本** `pa3_05+06` = 262,144 B：phrase 表
  128 項（每項 8 B：3 B 起始 + 3 B 結束），**76 個有效
  phrase（id 1–83，缺 8/12/20/42/50/73/78）**，樣本
  **260,946 B 連續鋪滿 `0x400–0x3FF51`、無間隙無重疊**，
  7.576 kHz 下合計約 **68.9 秒**，單 phrase 656–9,189 B
  （0.17–2.43 秒）。對照 pnickj：52 phrase、175,132 B、
  約 46.2 秒。本作 OKI 用量約 1.5 倍、phrase 平均更長，
  語音/SFX 佔比可能更高；哪些是 BGM 鼓、哪些是 SFX/語音，
  待 sndref 指令掃描分類（本檔未做，不標籤猜測）。

### 轉 32X 路線（評估）

1. **BGM**：KotR/pnickj 管線原樣重跑（sndref 錄製 →
   drop-echo → 串流 bundle → spread）。體積預算 200–350 KB
   （估算）。風險點同 pnickj：無純 echo 的判斷題曲目、
   每圈變化曲目、LFO 校準——都要掃描後才知道。
2. **OKI → PWM**：整段原佈局搬入（262,144 B），SH-2 PWM
   4-voice ADPCM 混音（KotR M11C `pwm_oki.c`）直接複用；
   phrase 表格式與 pnickj 相同（已實測解析成功）。
   不需 sample 轉換、不需 DSP 模擬——這正是「不是 QSound」
   的最大紅利：QSound 是 sample-based 多聲道 DSP，音樂本體
   就在 sample ROM 裡，轉 PWM 會是逐聲道渲染的量級問題；
   本作音樂在 FM 暫存器串流裡，已有成熟管線。
3. **Z80 player**：KotR M8D/M10 播放器沿用（mailbox、bank
   window 串流、wait-debt）；需確認本作 driver 的 tick 與
   指令地圖後調整路由表，屬例行工作。
4. **容量**：聲音總計約 470–620 KB（OKI 256 KB + BGM
   200–350 KB + player 8 KB），在 SSF/CD 方案下不是瓶頸。

## 5. 未驗證 / 下一步（誠實清單）

- gfx 組裝未與 MAME `:gfx` dump 做 byte-identical 對照
  （pnickj 已做、本作待補；證據目前是 SHA-1 定義相符 +
  連貫性）。
- CPS-B 各層 bank 偏移、palette page、scroll1 單位、
  rowscroll 使用與否：待 capture 像素對照。
- Z80 指令地圖、tick、BGM 曲數與 echo 型態、OKI phrase
  分類（鼓/SFX/語音）、YM 合成 SFX 是否存在：待 sndref
  全掃描（pnickj SOUND §1 方法）。
- SSF + 32X 在 PicoDrive 的上限與切換行為：待最小 ROM
  實測；CD 32X 路線有 WoF_32X 經驗但本作未評估載入時序。
- Render 率：pnickj M3 在 MAME 約 2.8 fps（dirty-cell）；
  本作背景是大型名畫、角色大，dirty-cell 覆蓋率未知，
  是圖形面除容量外的第二風險，待 harness 量測。
- 68000 程式 1 MB（pnickj 4 倍）的轉譯規模、EEPROM 與
  保護變換處理：worker A 範圍，本檔不結論。

## 6. 一句話結論

Pang! 3 不是 CPS-2/QSound，而是晚期 CPS-1：聲音與圖形
格式都落在 KotR/pnickj 已解的管線內，唯一新問題是圖形
4 MB 全打包塞不進 4 MB 卡帶——用 M17 已定案的 SSF/CD
容量方案解，不要重蹈選擇性打包。
