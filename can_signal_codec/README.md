# CAN 訊號編解碼器（signal pack / unpack）

純 C、可在 PC 編譯與單元測試的 CAN 訊號編解碼器，實作 DBC 最核心的概念：
**「把工程值塞進 CAN frame 的某幾個 bit，或從 frame 解出來」**。

> 這是「沒有開發板也能展示 C 實力」的作品：重點在 `struct`、`pointer`、
> **bit operation**（跨 byte 取/塞位元）、邊界處理與單元測試。

---

## 它解決什麼問題

CAN frame 的資料區只有 8 個 byte。真實 ECU 會把多個訊號（車速、檔位、溫度…）
依「起始位元 + 長度」緊密塞在這 8 byte 裡。本模組負責這層 **bit 級的打包/解包**：

```
工程值 88.88 km/h ──(scale 0.01)──► raw 8888 ──(bit0,len16)──► data[0..1] = B8 22
data[0..1] = B8 22 ──(unpack)──► raw 8888 ──(× 0.01)──► 88.88 km/h
```

---

## 設計重點

- **兩層分離，最大化可攜性**
  - Raw 層（`CAN_SignalPackRaw` / `CAN_SignalUnpackRaw`）：**純整數位元搬移、無浮點**，
    可直接搬到 MCU。
  - Phys 層（`...RawToPhys` / `...PhysToRaw`）：raw ↔ 工程值（scale/offset），用到 `double`。
- **不含任何 MCU 標頭**：`CAN_Frame_t` 為可攜型別，與 Nuvoton `STR_CANMSG_T` 概念對齊。
- **位元排列採 little-endian / Intel 格式**（車用最常見）；Motorola 格式列為延伸 TODO。
- **逐位元搬移**而非取巧位移：跨 byte 邊界永遠正確，可讀性優先。
- House style：Hungarian 前綴、無 malloc、`if/else`、`|` 做位元旗標。

---

## 檔案

| 檔案 | 內容 |
|------|------|
| `can_frame.h` | 可攜的 `CAN_Frame_t` 訊框型別 |
| `can_signal.h` | 訊號定義 `CAN_Signal_t` 與編解碼 API |
| `can_signal.c` | 實作（位元運算、符號延伸、縮放） |
| `test_can_signal.c` | 6 組、共 15 項 `assert` 式單元測試 |
| `can_mask.h` / `can_mask.c` | CAN 接收遮罩計算器：輸入想收的 ID 範圍 → 算出比對 ID + mask |
| `test_can_mask.c` | mask 計算器的 29 項單元測試 |
| `can_rx_buffer.h` / `can_rx_buffer.c` | 收訊緩衝兩策略：覆蓋式單格(狀態) vs SPSC 環形佇列(事件) |
| `test_can_rx_buffer.c` | 緩衝策略的 28 項單元測試（含慢消費者情境） |
| `dash_actor.h` / `dash_actor.c` | 「儀表板 Actor」：信箱 + 私有狀態 + 非阻塞 Step，整合上面三塊 |
| `test_dash_actor.c` | actor 的 16 項單元測試（ISR 投遞→Step 消化→驗證狀態、多實例隔離） |

---

## 編譯與測試

```sh
# 訊號編解碼器
gcc -Wall -Wextra -std=c11 can_signal.c test_can_signal.c -o test_can_signal
./test_can_signal

# 接收遮罩計算器
gcc -Wall -Wextra -std=c11 can_mask.c test_can_mask.c -o test_can_mask
./test_can_mask

# 收訊緩衝策略（state vs event）
gcc -Wall -Wextra -std=c11 can_rx_buffer.c test_can_rx_buffer.c -o test_can_rx_buffer
./test_can_rx_buffer

# 儀表板 Actor（整合 signal + buffer + actor）
gcc -Wall -Wextra -std=c11 can_signal.c can_rx_buffer.c dash_actor.c test_dash_actor.c -o test_dash_actor -lm
./test_dash_actor
```

預期輸出（節錄）：

```
test_multi_signal_frame:
  [PASS] speed
  [PASS] gear
  [PASS] temp
  frame data = B8 22 03 1E 00 00 00 00
=======================================
PASS = 15, FAIL = 0
```

測試涵蓋：round-trip 一致性、Intel 位元擺放、跨 byte 邊界、有號數符號延伸、
工程值縮放、以及「一個 frame 裝多個訊號」的真實情境。

---

## 延伸 TODO

- [ ] 支援 big-endian / Motorola 位元排列
- [ ] 加入訊號值域檢查（min / max 飽和）
- [ ] 從簡化版 `.dbc` 文字載入訊號定義
- [ ] 接到上層：把解出的訊號餵進最小 UDS / 應用邏輯
