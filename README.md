# CAN Bus 實作學習專案 — Nuvoton M480

> 透過 Nuvoton M480（Cortex-M4）的 CAN 周邊，從暫存器到 bus 行為完整跑通 CAN 收發、
> 過濾與錯誤處理，並整理成可面試的學習筆記。
>
> 目標職缺：**車用嵌入式軟體工程師（C / MCU / CAN）**

---

## 這個專案是什麼

我用 Nuvoton M480 BSP 的 CAN 範例為基礎，**讀懂、跑通、並延伸**了 CAN Normal mode 的
收發流程。重點不在「跑出範例」，而在於：

- 把每一行 code 對應到 **CAN 協定觀念**（frame 結構、仲裁、bit timing、錯誤狀態機）。
- 實機驗證 **Message Object 硬體過濾** 與 **Bus-Off 觸發/恢復**。
- 用 **示波器 / 邏輯分析儀 / CAN 工具 / UART log** 做問題釐清，並寫成分析紀錄。

---

## 對應職缺能力對照

| 職缺要求 | 在本專案的對應 |
|----------|----------------|
| C 語言：struct / pointer / bit operation | `STR_CANMSG_T` 操作、暫存器 `&= ~Msk / \|= ` 設定 |
| MCU 周邊：interrupt / timer / GPIO | CAN ISR、NVIC、MFP 腳位設定、UART debug log |
| CAN：訊號收發、log 分析 | Normal mode Tx/Rx、Message Object 過濾、UART/CAN trace |
| 通訊狀態與錯誤分析 | TEC/REC 計數、EWARN / Bus-Off 中斷與恢復 |
| 硬體整合 / bring-up | transceiver 接線、120Ω 終端、示波器量測 |
| 工具使用 | 示波器、邏輯分析儀、PCAN / CANalyzer、UART |
| 撰寫技術文件 | 本 repo 的註解 code、問答清單、實驗紀錄 |
| 加分：UDS / XCP / CAN-FD | 見「延伸 Roadmap」 |

---

## 檔案導覽

| 檔案 | 內容 |
|------|------|
| [`CAN_NormalMode_Tx_Rx_annotated.c`](CAN_NormalMode_Tx_Rx_annotated.c) | M480 CAN 範例的**逐行中文註解版**，標出觀念 / 面試 / JD 重點 |
| [`CAN_面試問答清單.md`](CAN_面試問答清單.md) | **23 題 CAN 面試問答**，含暫存器佐證與必背速查表 |
| [`CAN_面試問答清單.html`](CAN_面試問答清單.html) | 上表的離線 HTML 版（難度徽章、表格、深色模式）；由 [`tools/md_to_html.py`](tools/md_to_html.py) 從 `.md` 產生 |
| [`can_signal_codec/`](can_signal_codec/) | **純 C、可在 PC 編譯測試**：訊號 pack/unpack（DBC）、接收遮罩計算器、收訊緩衝（state vs event）、儀表板 Actor（信箱+私有狀態+非阻塞 Step）；共 88 項單元測試全過 |
| `docs/` | 圖表、實驗照片、log、示波器截圖（見下方實驗紀錄） |

---

## 核心知識（我能講清楚的部分）

> 詳細問答見 [`CAN_面試問答清單.md`](CAN_面試問答清單.md)，這裡列我掌握的主軸。

1. **Frame 結構**：STD(11-bit) / EXT(29-bit) ID、DLC(0~8 byte)、Data/Remote frame、CRC + ACK。
2. **仲裁**：顯性蓋隱性、ID 數字小者優先、非破壞性仲裁。
3. **Bit timing**：Tq 分段、取樣點 75~87.5%，全 bus 節點需一致。
4. **錯誤狀態機**：TEC/REC 由硬體維護；Error-Active → Passive → **Bus-Off(TEC≥256)**；
   只有 TEC 會 Bus-Off，REC 上限 127。門檻為協定寫死，韌體只能讀 `CAN_ERR` / `CAN_STATUS`。
5. **Message Object 過濾**：Normal mode 32 個 Object 各自過濾 ID，硬體丟掉不相關訊息，省 CPU。
6. **Controller vs Transceiver**：M480 內建 CAN **controller**（協定層、有暫存器）；
   外接 **transceiver**（如 SN65HVD230，純類比電平轉換、無暫存器）才上實體差動 bus。
   圖見 [`docs/can_controller_vs_transceiver.svg`](docs/can_controller_vs_transceiver.svg)
   與分類心法 [`docs/smart_vs_dumb_peripheral.svg`](docs/smart_vs_dumb_peripheral.svg)。
7. **中斷 vs 輪詢**：ISR 要短、要清 pending、共享變數要保護；用快照而非重讀 IIDR。
8. **送出兩階段優先權**：①控制器內部挑「信箱編號最小」的待送訊息（不看 ID）；
   ②上 bus 與其他節點撞車時才比 **ID**（小者贏）。圖見
   [`docs/can_tx_two_stage_priority.svg`](docs/can_tx_two_stage_priority.svg)。
9. **分層思想**：CAN 落在 OSI 實體層＋資料鏈結層；UDS/XCP 疊在應用層。這與韌體
   App→Protocol→…→BSP 是同一種「按關注點切責任、依賴單向向下、可替換」的設計。
   圖見 [`docs/osi_vs_firmware_layering.svg`](docs/osi_vs_firmware_layering.svg)。

---

## 硬體架構

```
┌──── M480 晶片內 ────┐   ┌─ 外接 IC ─┐   ┌─ 實體 bus ─┐
│ CPU → CAN Controller│   │   CAN      │   │            │
│      (C_CAN 控制器) │   │ Transceiver│   │  雙絞線     │
│ CAN_TX ────────────→│──→│ TXD    CANH│──→│  CAN_H ──┬─ │
│ CAN_RX ←────────────│←──│ RXD    CANL│──→│  CAN_L ──┤  │
└─────────────────────┘   └────────────┘   └────[120Ω]┘  │
      邏輯電平 0/3.3V        轉差動電壓      兩端各 120Ω
```

- CAN0：`PA.4 = CAN0_RXD`、`PA.5 = CAN0_TXD`
- CAN1：`PE.6 = CAN1_RXD`、`PE.7 = CAN1_TXD`
- bus 速率：500 kbps，Normal mode
- 終端：bus 物理兩端各一顆 120Ω，跨接於 CAN_H ↔ CAN_L（量測應約 60Ω）

---

## 實驗紀錄

> 以下為實機驗證項目。打勾代表已完成；截圖 / log 放在 `docs/`。

### 實驗 1：Normal mode 收發 + Message Object 過濾
- [ ] CAN0 送 3 筆（STD 0x7FF、EXT 0x12345、EXT 0x7FF01），CAN1 用 MSG(0)/(5)/(31) 過濾接收
- [ ] UART log 證明只有設定的 ID 被收下
- 證據：`docs/exp1_uart_log.png`、`docs/exp1_setup.jpg`

### 實驗 2：Bus-Off 觸發與恢復
- [ ] 拔掉終端電阻 / 移除接收節點，觀察 EWARN → BOFF 中斷
- [ ] 驗證重新 init 的恢復流程
- 證據：`docs/exp2_busoff_log.png`

### 實驗 3：示波器 / 邏輯分析儀量測
- [ ] 量 CAN_H / CAN_L 差動波形，標出顯性/隱性電壓
- [ ] 抓一個完整 frame，對照 ID / DLC / Data
- 證據：`docs/exp3_scope.png`

### 實驗 4：Polling vs Interrupt
- [ ] 兩種收法都實作，比較 CPU 行為
- 證據：說明於 `docs/exp4_notes.md`

---

## 延伸 Roadmap（對應職缺加分項）

- [ ] **最小 UDS 服務**：實作 `0x10` Session Control、`0x22` ReadDataByIdentifier
- [ ] **ISO-TP 分段**：讓 >8 byte 的 UDS 訊息可拆/組
- [ ] **CAN-FD**：payload 64 byte、資料段加速（BRS）
- [ ] **透過 CAN 做 firmware update**：結合 dual-bank bootloader
- [x] **DBC / 訊號表（編解碼層）**：純 C 訊號 pack/unpack，15 項單元測試全過 → [`can_signal_codec/`](can_signal_codec/)
- [ ] **最小 UDS 服務**：在訊號層之上實作 `0x10` / `0x22`（下一塊）

---

## 開發環境

- MCU：Nuvoton M480（Cortex-M4）
- 工具鏈：Keil MDK（armclang）
- transceiver：SN65HVD230（3.3V）
- 量測：示波器、邏輯分析儀、（PCAN / CANalyzer）
- 範例來源：Nuvoton M480 BSP — `SampleCode/StdDriver/CAN_NormalMode_Tx_Rx`

---

## 參考資料

- Nuvoton M480 Technical Reference Manual — CAN 章節
- Bosch CAN Specification 2.0 / ISO 11898-1
- ISO 14229（UDS）、ISO 15765-2（ISO-TP）
