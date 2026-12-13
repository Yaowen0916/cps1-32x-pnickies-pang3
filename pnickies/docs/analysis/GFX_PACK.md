# Pnickies (pnickj) 32X — 圖形全打包（子任務 B）

日期：2026-12-13。非商業；只使用自備的 `pnickj.zip`
（SHA-1 `6942354c3a8fc95f7dab3ee447fa379c65c5aabc`，結束時驗證未修改）。
`gfx.bin` / `gfx_packed4.bin` 含遊戲資產，**不散布**；可重現的是
`analysis/pack_gfx.py`（讀 自備的 `work/pnij_*`）。

## 結論先行

- **全打包完成，不做選擇、不壓縮**：16 × 128 KB gfx ROM 全部組裝成
  **2,097,152 bytes（2 MB）** 的 CPS-1 gfx region，裝進 4 MB 卡帶只佔一半。
  KotR 選擇打包造成的破圖 item / 缺 tile 風險在這裡**結構上不存在**——
  任何 tile code、任何 CPS-B bank 偏移，位元組都在。
- **與 MAME dump byte-identical 已證明**（不是推導）：組裝影像 SHA-1
  `8bfcb7cb1bdde1784068e2ed31978f7042017909`，與 MAME 0.264 執行時
  `:gfx` region dump 的 SHA-1 完全相同。
- 另產同大小的 **4bpp packed 版** `gfx_packed4.bin` 供 SH-2 快速 blit，
  round-trip 回 planar 與 `gfx.bin` byte-identical（無損證明在腳本內 assert）。
  **卡帶只放其中一份**，建議放 packed4（見 §4）。

## 1. 組裝順序（MAME `-listxml pnickj` 權威偏移）

與 KotR 不同：KotR 是 8 × 512 KB word 交錯；pnickj 是
**16 × 128 KB、ROM_SKIP(7) byte 交錯**，每 1 MB 一半、8 個檔案各佔
一個 byte slot：`gfx[base + i*8 + slot] = file[slot][i]`。

| base | slot 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|---|
| `0x000000` | `pnij_09.4b` | `pnij_01.4a` | `pnij_13.9b` | `pnij_05.9a` | `pnij_26.5e` | `pnij_18.5c` | `pnij_38.8h` | `pnij_32.8f` |
| `0x100000` | `pnij_10.5b` | `pnij_02.5a` | `pnij_14.10b` | `pnij_06.10a` | `pnij_27.7e` | `pnij_19.7c` | `pnij_39.9h` | `pnij_33.9f` |

天真數字順序（01,02,05,…）是錯的。16 個輸入檔的 SHA-1 已逐一與
MAME listxml 的期望值核對，**16/16 相符**（表在 `pack_gfx.py` 內）。

## 2. 驗證

| 檢查 | 結果 |
|---|---|
| 輸入檔 SHA-1 vs MAME listxml | 16/16 相符 |
| `gfx.bin` SHA-1 | `8bfcb7cb1bdde1784068e2ed31978f7042017909`（2,097,152 B） |
| MAME `:gfx` region dump SHA-1 | 同上，**byte-identical** |
| `gfx_packed4.bin` SHA-1 | `2963033f6f62b306fe2616e2748e6ab82794a41a`（2,097,152 B） |
| packed4 → planar round-trip | 與 `gfx.bin` byte-identical（無損） |
| 像素連貫性（非空白 16×16 鄰像素同 pen 率） | MAME 順序 heq 0.739 / veq 0.664；天真順序 0.701 / 0.644 |
| 空白 16×16 tile 率 | MAME 順序 39.6%（6,484/16,384）；天真順序只有 15.5%——對齊正確時空白 tile 才會整塊空白，弱證據與 hash 證明方向一致 |

MAME dump 方法：同 KotR M5（Lua 讀 `manager.machine.memory.regions[":gfx"]`），
rompath 在 /tmp（symlink 自備的 zip + 260 B 全零 `ioc1.ic7` placeholder，
同 KotR 做法；`pkb10b.1a` 為 nodump 警告，不影響 gfx region）。
Dump 檔 hash 比對後已刪除，未保留資產副本。

## 3. Tile 格式說明（SH-2 renderer 契約）

CPS-1 通用格式，pen 解碼同 KotR `work/m6gfx/cpsgfx.py:pens`
（KotR 已以 MAME snapshot 像素對照證明此公式）：

- **Raw（`gfx.bin`）**：4-byte group 為單位，一 group = 水平 8 像素。
  byte k（0–3）是 bitplane k；像素 j（0 = 最左）的 pen bit k =
  `(byte_k >> (7-j)) & 1`。**Pen 15 = 透明**（四 plane 全 1）。
- **16×16 tile**（sprite / scroll2）= 128 B = 32 group：
  row r = group 2r（px 0–7）+ group 2r+1（px 8–15）。
  全區共 16,384 個（code `0x0000–0x3FFF`，若 bank base 為 0 則直接索引）。
- **32×32 tile**（scroll3）= 512 B = 128 group：row r = group 4r..4r+3
  由左至右。全區共 4,096 個。
- **8×8 tile**（scroll1）：KotR 是 64 B 的 16×8 單位取左半
  （group stride 2）、bank 在 gfx `+0x200000`；pnickj 全區只有 2 MB，
  bank 偏移必不同，**待 capture 子任務以像素對照定案**（見 §5）。
  全打包的好處：不管偏移是多少，資料都在，不需重打包。
- **Packed4（`gfx_packed4.bin`，建議入卡帶）**：tile/group 順序與
  offset 與 raw 完全相同，只是每 group 的 8 個 pen 預解碼成 4 byte，
  每 byte 兩像素、高 nibble = 左像素。16×16 code c 在 `c*128`，
  row r 在 `+r*8`，左半 `+0`、右半 `+4`。SH-2 blit 只需取 nibble、
  pen 15 跳過、查 palette，不必每像素 gather 四個 plane bit。
  FlipX：row 內 byte 序反轉 + 每 byte nibble 對調（可用 256-entry 表）；
  FlipY：row 序反轉。
- Attr（CPS-1 通用、KotR 已驗，pnickj 待 capture 確認）：
  palette = `attr & 31`，flipX `0x20`，flipY `0x40`，
  sprite 多 tile 尺寸在 attr 高 nibble。Palette RAM 每 page
  512 entries（32 組 × 16 色），值為 `0xF`+RGB nibble。

## 4. 卡帶預算（4 MB）

| 項目 | 大小 |
|---|---|
| gfx（raw 或 packed4，二選一） | 2,097,152 B（50%） |
| OKI 樣本（`pnij_24/25`） | 262,144 B |
| 剩餘給 SH-2 程式 + 原程式資料表 + MD boot + 聲音串流 | ≈ 1.75 MB |

對照 M1：轉譯程式只有 9,805 insns。空間寬裕，不需 SSF、不需壓縮、
不需選擇打包。備註（不做，僅記錄）：最後 256 KB
（`0x1C0000–0x1FFFFF`）全空白、非空白 16×16 tile 只到 code `0x373F`，
若日後卡帶真的吃緊，截尾可省 256 KB 且不破壞直接索引（超界 code 需
guard）；unique 非空白 tile 8,033 個，去重理論上可壓到約 1 MB，
但會破壞 code 直接索引與 bank 語意，**不建議**。

## 5. 內容統計與未定事項

- 非空白 16×16 tile 9,900 個（unique 8,033）；空白 6,484 個且
  raw pattern 只有一種（全 `0xFF`）。Pen 15 佔全部像素 63.6%。
- 密度分佈（64 KB chunk 的非空白 16×16 數 /512）：
  `0x0C0000–0x11FFFF`（tile `0x1800–0x23FF`）幾乎全滿（511–512/512，
  像是大背景或字型密區）；`0x130000` chunk 與尾段
  `0x1C0000–0x1FFFFF` 全空白；其餘 chunk 144–500 不等。
  完整數字可由 `pack_gfx.py` + `work/gfx_pack_stats.json` 重現。
- **未定（不在本子任務範圍，勿當已證）**：pnickj 的 CPS-B 各層
  bank 偏移、palette page 分配、scroll1 8×8 單位格式、attr 語意、
  優先序——需 harness/capture 以 MAME snapshot 像素對照定案
  （KotR M6B 方法）。本打包只保證「所有位元組都在、順序正確、
  格式可直接 blit」，不保證層別映射。
- 384→320 水平裁切是 renderer 的事，與打包無關（M1 已註 playfield 置中）。

## 6. 產物

- `work/gfx.bin`（2 MB，SHA-1 見 §2）— raw 全打包，MAME 證明。
- `work/gfx_packed4.bin`（2 MB，SHA-1 見 §2）— 4bpp packed，建議入卡帶。
- `work/gfx_pack_stats.json` — 上述統計。
- `analysis/pack_gfx.py` — 可重現組裝 + 驗證（輸入 SHA-1 核對、
  round-trip assert、連貫性對照）；只讀 自備的 `work/pnij_*`。
- 本檔 `analysis/GFX_PACK.md`。
