# CAN 面試問答清單

> 對應職缺：車用嵌入式軟體工程師（C / MCU / CAN）
> 用法：先遮住答案自己講一遍，講不順的標記起來。★ 越多越常考。
> 每題的「一句話版」是你緊張時至少要講出來的核心；「完整版」是有時間時的展開。

---

## 速查：必懂縮寫對照表

| 縮寫 | 全名 | 是什麼 | 範圍 / 重點 |
|------|------|--------|------------|
| **STD** | Standard ID | 11-bit 訊息 ID | `0x000~0x7FF`（最大 2047） |
| **EXT** | Extended ID | 29-bit 訊息 ID | `0x0~0x1FFFFFFF`；用 IDE bit 與 STD 區分 |
| **DLC** | Data Length Code | 這筆帶幾個 byte | 傳統 CAN 0~8；CAN-FD 可到 64 |
| **ID** | Identifier | 訊息身分證 | 不是位址，標示資料種類＋優先權（小者優先） |
| **TEC / REC** | Tx / Rx Error Counter | 送/收錯計數 | TEC≥256→Bus-Off；REC 上限 127 |
| **DBC** | — | CAN 訊號定義檔 | 描述某 ID 的某幾 bit 代表什麼訊號 |
| **ISO-TP** | ISO 15765-2 | CAN 分段傳輸 | 讓 >8 byte 的 UDS 訊息能拆/組 |

> 一筆訊息長相：`IdType=STD, Id=0x7FF, DLC=2, Data=[07,FF]`
> = 一筆標準 11-bit 訊息，ID 0x7FF，帶 2 個 byte，內容 07 FF。

---

## 一、CAN 基礎觀念

### Q1. 什麼是 CAN？為什麼車上要用它？ ★★
**一句話版**：CAN 是一種多主機(multi-master)、差動訊號、廣播式的串列匯流排,專為車內 ECU 之間可靠通訊設計。

**完整版**：
- **多主機 + 廣播**：bus 上每個節點都能主動發送,訊息沒有目的位址,而是用 **ID** 標示「這是什麼資料」,所有節點都收得到,各自決定要不要理會。
- **差動訊號(CAN_H / CAN_L)**：抗雜訊強,適合車內高干擾環境。
- **省線**：整車所有 ECU 共用兩條線,取代傳統一對一拉線,大幅減少線束重量。
- **內建錯誤偵測與容錯**:有 CRC、ACK、錯誤計數與 Bus-Off 機制,壞節點會自動退出,不拖垮整條 bus。

### Q2. CAN 是 OSI 七層的哪一層？ ★
**答**:CAN 本身定義的是 **實體層(部分)+ 資料鏈結層**。上面的應用層協定(如 **UDS、XCP、CANopen、J1939**)是另外疊上去的。這也是為什麼面試會把 CAN 和 UDS/XCP 分開問——它們不是同一層的東西。

### Q3. CAN 的 bus 為什麼兩端要接 120Ω 終端電阻？ ★★
**一句話版**:為了阻抗匹配,吸收訊號反射。

**完整版**:CAN 線是傳輸線,特性阻抗約 120Ω。兩端各接一顆 120Ω(並聯後等效 60Ω)讓訊號能量在末端被吸收,不會反射回來干擾後續位元。**少接或漏接** → 反射 → 取樣錯誤 → 大量 bit/form error → 很可能直接把節點打到 **Bus-Off**。這是新手最常踩、面試也最愛問的硬體題。

---

## 二、CAN Frame(訊框)結構

### Q4. 標準 frame(STD)和延伸 frame(EXT)差在哪？ ★★
**答**:
- **STD**:11-bit ID,最大 `0x7FF`。
- **EXT**:29-bit ID,最大 `0x1FFFFFFF`。
- 用 frame 裡的 **IDE bit** 區分。兩種可以同時存在於同一條 bus。
- 對應到 code:`STR_CANMSG_T.IdType` 填 `CAN_STD_ID` 或 `CAN_EXT_ID`。

### Q5. 一個傳統 CAN frame 最多帶幾 byte 資料? ★★
**答**:**最多 8 bytes**,由 **DLC(Data Length Code)** 欄位指定 0~8。
- 補一刀加分:**CAN-FD** 把 payload 拉到 **最多 64 bytes**,而且資料段可以用更高速率傳。

### Q6. Data frame 和 Remote frame 差在哪? ★
**答**:
- **Data frame**:實際帶資料的訊框(平常用這個)。
- **Remote frame(RTR)**:不帶資料,用來「請求」某個 ID 的節點回傳資料。現代設計大多改用週期性廣播,RTR 已較少用。
- code 對應:`STR_CANMSG_T.FrameType` = `CAN_DATA_FRAME` / `CAN_REMOTE_FRAME`。

### Q7. CAN frame 大致有哪些欄位? ★
**答**(由前到後):SOF → Arbitration → Control → Data → **CRC** → **ACK** → EOF。
每個欄位的意思:
- **SOF**(Start of Frame):起始位元,1 個顯性(0),標示一筆 frame 開始。
- **Arbitration**(仲裁段):放 **ID + RTR**。多節點同時送時就在這段逐位元比 ID 決定誰先送(見 Q8)。**RTR**:0=資料框、1=遙控框。
- **Control**(控制段):放 **IDE + DLC**。**IDE**(Identifier Extension,1 個 bit):0=標準 11-bit、1=延伸 29-bit;**DLC**(Data Length Code):資料幾個 byte(0~8)。
- **Data**:0~8 byte 資料。
- **CRC**:收方用來驗錯的檢查碼。
- **ACK**:收方確認「我有收到」。
- **EOF**(End of Frame):結束標記,**7 個連續隱性位元(1)**,故意違反 bit stuffing 規則當作結束旗標。
- 重點記:**有 CRC(收方驗錯)和 ACK(收方確認收到)**,這是 CAN 可靠性的來源。

---

## 三、仲裁機制(Arbitration)

### Q8. 兩個節點同時發送會不會撞在一起? CAN 怎麼解決? ★★★
**一句話版**:用 **ID 做非破壞性位元仲裁**,ID 數值小的(優先權高)贏,輸的自動退讓且資料不會毀損。

**完整版**:
- bus 有「顯性 dominant(邏輯 0)」和「隱性 recessive(邏輯 1)」,**顯性會蓋過隱性**(像 wired-AND)。
- 多個節點同時送,逐位元比較 ID:某個節點送隱性(1)卻在 bus 上讀到顯性(0),就知道自己輸了,**立刻停止發送、轉為接收**。
- 贏的節點完全不受影響,繼續把整個 frame 送完——所以叫 **非破壞性(non-destructive)仲裁**,沒有碰撞重傳的浪費。
- **結論:ID 數字越小,優先權越高。** 安全攸關的訊息(如煞車)會給小 ID。

---

## 四、Bit Timing(位元時序)★ 進階但很加分

### Q9. CAN 的 baud rate 是怎麼設出來的? ★★
**一句話版**:一個 bit time 被切成數個 **Time Quantum(Tq)**,分成 SYNC / PROP / PHASE1 / PHASE2 幾段,**取樣點(sample point)** 落在 PHASE1 結束處。

**完整版**:
- 每個 bit 分成幾段:**SYNC_SEG(同步)→ PROP_SEG(傳播延遲補償)→ PHASE_SEG1 → 取樣點 → PHASE_SEG2**。
- baud rate = CAN 時脈 ÷ 預除頻(BRP)÷ (一個 bit 的總 Tq 數)。
- driver 的 `CAN_Open(CAN, 500000, mode)` 內部就是在算 BRP、TSEG1、TSEG2 這些。
- **取樣點建議落在 75%~87.5%** 之間;車用常見 500k @ 87.5%。
- **SJW(Sync Jump Width)**:容許因為節點間時脈誤差做的重新同步幅度。
- **面試重點**:bus 上所有節點 **baud rate 和取樣點要一致**,否則通訊失敗。這也是兩塊板對接收不到時,第一個要懷疑的設定。

---

## 五、錯誤處理與 Bus-Off ★★★(車用最愛問)

### Q10. CAN 的錯誤狀態機有哪幾種? ★★★
**答**:每個節點維護兩個計數器 **TEC(送錯)** 和 **REC(收錯)**,依計數值在三個狀態間轉換:
| 狀態 | 條件 | 行為 |
|------|------|------|
| **Error-Active**(正常) | TEC 且 REC < 128 | 正常收發,偵測到錯會發「主動錯誤旗標」 |
| **Error-Passive** | TEC 或 REC ≥ 128 | 還能通訊,但只能發「被動錯誤旗標」,較不干擾 bus |
| **Bus-Off** | TEC ≥ 256 | **強制下線**,不能再收發 |

中間還有個 **Error-Warning(≥96)**:只是硬體發中斷提醒「錯誤變多了」,狀態仍是 Active。
> 對應 code:`CAN0_IRQHandler` 裡的 `EWARN_Msk` 和 `BOFF_Msk`。

**這套計數與門檻是「硬體」做的還是「韌體」做的?(常被追問)** ★★
- **全部由 CAN 控制器硬體自動維護,韌體不能改門檻。** 96/128/256 是 CAN 協定(ISO 11898-1 / Bosch CAN spec)寫死的,M480 的 CAN 是 Bosch **C_CAN** 相容模組,照規格實作。
- 韌體只能**讀**,讀這兩個暫存器:
  - **`CAN_ERR`**:`[7:0] TEC`(送錯計數,可到 255)、`[14:8] REC`(收錯計數,**規格上限 127**)、`[15] RP` 收方已達 passive。
  - **`CAN_STATUS`**:`[5] EPass`、`[6] EWarn`、`[7] BOff`,**皆為唯讀(Read Only)**。
- **關鍵差異:只有 TEC≥256 會 Bus-Off,REC 不會。** REC 上限 127 只到 Error-Passive。理由——收方的錯不該把自己踢下線,但送方持續送失敗就該退出。
- TEC/REC 的增減量:**送錯 +8 / 送對 −1;收錯 +1 / 收對 −1**——錯誤加得快、復原減得慢,是刻意設計。
- 硬體偵測到 BOff/EWarn 狀態改變會**自動發中斷**(`CAN_CON` 的 SIE 致能位),這就是 IRQHandler 收到 EWARN/BOFF 的來源。韌體是被動接收方。

### Q11. 什麼是 Bus-Off? 怎麼恢復? ★★★
**一句話版**:節點送錯太多(TEC≥256)被硬體強制下線;恢復方式是**重新進入再退出 init 模式**,讓硬體重新同步並把錯誤計數歸零。

**完整版**:
- 觸發:持續送失敗(常見原因:**沒接終端電阻、bus 短路、只有一個節點沒人 ACK、baud rate 設錯**)。
- 恢復:Nuvoton 的做法(看 IRQHandler):
  1. 設 `INIT | CCE` 進入設定模式
  2. 清掉 `INIT | CCE` 退出
  3. `while(CON & INIT)` 等硬體完成
- 規格上,硬體恢復前要在 bus 上偵測到 **128 次連續 11 個隱性位元**(代表 bus 空閒)才會真正回到 Error-Active。
- **面試加分**:可以講「自動恢復 vs 手動恢復」的取捨——車用安全考量有時故意不自動恢復,改由上層決策。

### Q12. 你只接一個 CAN 節點、自己送資料,會發生什麼? ★★
**答**:**會 Bus-Off**。因為 CAN frame 需要**至少一個別的節點回 ACK**,只有一個節點時沒人 ACK → 送方視為錯誤 → TEC 一直加 → 最後 Bus-Off。這就是為什麼 sample 要 CAN0 + CAN1 兩個一起跑(或兩塊板)。**這題超愛考,因為很多人實機第一次就踩。**

### Q13. CAN 有哪幾種錯誤偵測機制? ★
**答**:五種——**Bit error、Stuff error、CRC error、Form error、ACK error**。
- **Stuff error**:CAN 規定連續 5 個相同位元後要插入一個相反位元(bit stuffing),用來維持同步;違反就是 stuff error。

---

## 六、Message Object / 過濾(對應 Normal mode)★★

### Q14. Nuvoton CAN 的 Message Object 是什麼? Basic mode 和 Normal mode 差在哪? ★★★
**一句話版**:Normal mode 有 32 個 Message Object,每個可獨立設定要收/送哪個 ID,**硬體幫你過濾**;Basic mode 沒有 Message RAM,直接收發、不過濾。

**完整版**:
- **Normal mode**:
  - 32 個 Object,設定 `CAN_SetRxMsg(CAN, MSG(5), CAN_EXT_ID, 0x12345)` 就讓 Object 5 專收 0x12345。
  - bus 上其他 ID 的訊息**硬體直接丟掉,不打擾 CPU** → 省效能、不漏接。
  - 這是**車用 ECU 的標準用法**:一台 ECU 只關心幾十個 ID,硬體過濾掉其餘上千個。
- **Basic mode**:沒有 Object RAM,軟體要自己判斷收到的是不是想要的 → CPU 負擔大、容易漏。當對照組理解就好。
- **加分講法**:真實晶片過濾還有 **mask(遮罩)**,可以設「ID 的某幾個 bit 不比較」,一個 Object 收一群 ID。

**Message RAM 是什麼?** 控制器內一塊專用 RAM,存那 32 個 Message Object。每個 Object = `ID + Mask + Control(DLC/方向/EOB) + Data[8]`。CPU 不直接讀寫它,要透過 **IF(Interface)暫存器**當窗口搬資料。Basic mode 就是「繞過 Message RAM、直接用 IF1/IF2 當收發 buffer」。

**多 mailbox 為什麼有 FIFO?** 一格只能裝一封,burst 來會被蓋掉(MsgLst)。把多格串成 FIFO(用每格的 **EOB** 位標記區塊),硬體依序填、CPU 依序讀 → 先進先出,**多了 N 格緩衝深度,撐住突發**。這就是 `can_rx_buffer` 軟體環形佇列的硬體版(在 bus↔CPU 這層做緩衝)。

**CAN 的四種模式(M480 / C_CAN)** ★★
- **Normal**:用 32 個 Message Object,硬體過濾,真實 ECU 用這個。
- **Basic**:測試模式,繞過 Message RAM、直接 IF 收發、不過濾,只適合學習。
- **Loopback(LBACK)**:TX 內部接回 RX,訊號不出 bus,硬體自己給 ACK → **單板就能自測、不會 Bus-Off**(沒第二塊板時超好用)。
- **Silent / Listen-only**:**只收不送**(連 ACK 顯性位都不發),完全不干擾 bus → **CAN 分析儀(CANalyzer/PCAN listen-only)被動監聽**就是用這個。
- 前兩個由 `CAN_Open()` 的 mode 參數選;後兩個在 TEST 暫存器(`CAN_EnterTestMode`)。

**mask 實際怎麼用(M480 BSP)** ★★
- 把 `CAN_SetRxMsg()` 換成 **`CAN_SetRxMsgAndMsk()`** 即可,收訊流程完全不變;它會自動開啟 `UMASK` 位讓硬體拿 mask 過濾。
- mask 位元語意:**bit=1 → 要比對(必須相等)、bit=0 → 不管(don't care)**。
- 例:用一個信箱收 `0x200~0x20F`(低 4 位變動):
  ```c
  CAN_SetRxMsgAndMsk(CAN0, MSG(5), CAN_STD_ID, 0x200, CAN_STD_ID_MASK(0x7F0));
  //  mask 0x7F0 = 111 1111 0000：高 7 位比對、低 4 位放行 → 一格吃 16 個 ID
  ```
  收進來後 `rrMsg.Id` 仍是實際完整 ID,可再用 `switch` 細分。
- **限制(會考)**:mask 只能收「對齊的 2 的次方」區塊。想要 `0x200~0x205` 會連 `0x206/0x207` 一起收 → 實務是 **mask 硬體粗篩 + 軟體細篩**。
- 對應作品:[`can_signal_codec/can_mask.*`](../can_signal_codec) 有一支純 C 的 mask 計算器(輸入想收的 ID 範圍 → 算出比對 ID 與 mask),含單元測試。

---

## 七、中斷 vs 輪詢(對應 ISR / NVIC)★★

### Q15. 收 CAN 訊息要用 polling 還是 interrupt? 怎麼取捨? ★★
**答**:
- **Polling**:寫法簡單、時序可預期,但 CPU 一直空轉問狀態,浪費效能、會阻塞其他工作。適合很單純的 demo。
- **Interrupt**:有資料才打斷 CPU,效率高、不阻塞主流程。代價是要小心:**ISR 要短**、與主程式共享的變數要做臨界區保護、要記得清中斷 pending(否則一直重複觸發)。
- **我的實作觀點**(呼應 RTOS-ready):ISR 只設旗標 / 把資料丟進 queue,真正的處理放回主迴圈或 task,ISR 不做耗時的事(例如不在 ISR 裡 printf)。

### Q16. 進中斷後第一件事做什麼? ★
**答**:讀中斷來源暫存器(Nuvoton 是 **IIDR**)判斷是哪個來源——是狀態/錯誤中斷(0x8000)還是某個 Message Object(編號+1)。處理完**一定要清中斷 pending bit**,否則會一直重入。

### Q17. 為什麼要用「進中斷當下讀到的 IIDR 快照」,而不是中斷裡重複讀 IIDR? ★
**答**:IIDR 是會即時變動的硬體暫存器,如果處理過程中又有別的 Object 觸發,重讀可能拿到不同值,造成清錯中斷或邏輯錯亂。用**進 ISR 當下的快照變數**比較安全。(這正是註解版 `CAN1_IRQHandler` 比 `CAN0_IRQHandler` 好的地方。)
> 補充:IIDR 全名 **Interrupt Identifier Register**,值是「目前優先權最高的待處理中斷來源」(0=無、1~32=第(值−1)號 Message Object、0x8000=狀態/錯誤),清掉後會自動指向下一個——不是固定信箱位址。

### Q17b. CAN 訊息「處理不及」要怎麼設計? ★★★(系統設計題)
**一句話版**:ISR 立刻把硬體抽乾、丟進軟體緩衝(SPSC,免鎖),主迴圈非阻塞消化;先把每個 ID 分成**狀態 vs 事件**用不同緩衝策略,真的過載就**有計畫地丟次要、並計數回報**,絕不靜默壞掉。

**完整版**:
- **先分類(最關鍵)**:
  - **狀態(State)**——車速、水溫:**只要最新值** → 用「覆蓋式單格」,新蓋舊反而對,**永遠沒有 backlog**,過慢也不掉重要資訊。
  - **事件(Event)**——按鈕、故障、命令:**每筆都要** → 用「環形佇列」保序,滿了才丟並 **計 overrun**。
- **ISR 當路由器**:讀 IIDR → 依 Message Object 把這筆塞進「對應 actor 的 queue」→ 清 pending。一個 actor = 一個關注點 = 自己的 queue + 私有 state。
- **分優先權**:安全訊息(煞車)與次要(儀表亮度)分不同 queue;上 RTOS 後不同 actor = 不同 task 優先權,排程器**自動**讓重要的先處理。
- **真的過載時的工具箱(依序)**:① 硬體過濾/mask 收緊,少收沒用的 → ② 分優先權保住安全訊息 → ③ 加速消費(PDMA 解放 UART/SPI/ADC,留 CPU 給 CAN;拆短非阻塞)→ ④ overrun 計數 + 點 **DTC**(UDS `0x19` 可讀),讓系統知道、可回報。
- **原則**:寧可**有計畫地丟次要資料並讓系統知道**,也不要靜默壞掉。
- **PDMA 注意**:M480 的 CAN 用 interface 暫存器+Message Object 存取,**一般不掛 PDMA**;PDMA 是給 UART/SPI/ADC 那種高頻資料流用的,間接幫 CAN 省 CPU。
- 對應作品:[`can_signal_codec/can_rx_buffer.*`](../can_signal_codec) 有覆蓋式單格 vs 環形佇列的可測試對照(28 項測試)。

---

## 八、硬體 / Bring-up(對應 JD 條 5、7)★★

### Q18. MCU 的 CAN_TX/CAN_RX 腳位可以直接接到另一台 MCU 嗎? ★★
**答**:**不行**。MCU 腳位是邏輯電平(TTL),要中間接一顆 **CAN transceiver**(如 TJA1050、SN65HVD230、MCP2551)把它轉成 bus 上的 **差動訊號 CAN_H / CAN_L**,才能上 bus。CAN 控制器(在 MCU 內)和 CAN 收發器(transceiver,外掛 IC)是兩個東西,面試常分開問。

**完整訊號鏈(背起來)**:
```
┌──── M480 晶片內 ────┐   ┌─ 外接 IC ─┐   ┌─ 實體 bus ─┐
│ CPU → CAN Controller│   │   CAN      │   │            │
│      (C_CAN 控制器) │   │ Transceiver│   │  雙絞線     │
│ CAN_TX ────────────→│──→│ TXD    CANH│──→│  CAN_H ──   │
│ CAN_RX ←────────────│←──│ RXD    CANL│←──│  CAN_L ──   │
└─────────────────────┘   └────────────┘   └────────────┘
      邏輯電平 0/3.3V        轉差動電壓      兩端各 120Ω
```

| 區塊 | 在哪 | 做什麼 | 訊號形式 |
|------|------|--------|---------|
| **CAN Controller** | M480 晶片**內建** | 組/拆 frame、仲裁、CRC、ACK、TEC/REC、Bus-Off | 邏輯電平 TX/RX |
| **CAN Transceiver** | **外接獨立 IC** | 邏輯電平 ↔ 差動電壓互轉、驅動、保護 | 差動 CAN_H/CAN_L |
| **實體 bus** | 車上線束 | 傳輸 | 雙絞線 + 兩端 120Ω |

**為什麼非要 transceiver**:①邏輯電平(單端 0/3.3V)≠ bus 差動電壓(顯性 CANH≈3.5V/CANL≈1.5V,隱性都≈2.5V);②bus 長、節點多,需要驅動電流;③需 ESD/過壓/共模保護,MCU 腳位扛不住車上電氣環境。

**常見型號**:TJA1050/1051(NXP 5V)、**SN65HVD230(TI 3.3V,接 M480 方便)**、MCP2551/2562(Microchip)、CAN-FD 用 TJA1044/TCAN1042。

**transceiver 不是「智慧周邊」**:它**沒有暫存器、沒有指令集、沒有數位介面**,韌體不對它下命令。它是純類比的電平轉換器,通電後自動把 TX→bus、bus→RX。唯一的「設定」是 STBY/RS 待機腳(用 GPIO 或電阻拉電平選 normal/standby),不是用通訊指令。所有「智慧」都在 MCU 內的 controller。

### Q19. 實機收不到資料,你會怎麼一步步排查? ★★★(情境題,展現除錯能力)
**答**(照順序講,展現系統性):
1. **接線**:CAN_H 對 CAN_H、CAN_L 對 CAN_L,有沒有共地。
2. **終端電阻**:兩端各 120Ω 有沒有接,量一下 bus 應約 60Ω。
3. **transceiver**:供電、待機腳(STBY/RS)是否拉對。
4. **baud rate / 取樣點**:兩節點是否一致(最常見軟體錯誤)。
5. **節點數**:是不是只有一個節點沒人 ACK(會 Bus-Off)。
6. **工具**:用 **示波器**看 CAN_H/CAN_L 波形、**邏輯分析儀**或 **PCAN/CANalyzer** 抓 trace,看到底有沒有訊框、ID 對不對、有沒有 error frame。
7. **過濾設定**:收方 Message Object 的 ID/mask 是否真的涵蓋送方的 ID。
> 這題把 JD 條 7(debugger/示波器/邏輯分析儀/CAN 工具)全帶到了,務必練熟。

---

## 九、應用層協定(加分項:UDS / XCP)★

### Q20. UDS 是什麼? ★★
**答**:**UDS(Unified Diagnostic Services, ISO 14229)** 是跑在 CAN 之上的**車用診斷協定**。用「service ID + 參數」的請求/回應模式,常見服務:
- `0x10` DiagnosticSessionControl(切換診斷會話)
- `0x22` ReadDataByIdentifier(讀某個資料,如車速、故障碼)
- `0x2E` WriteDataByIdentifier(寫參數)
- `0x14`/`0x19` 讀清除 DTC(故障碼)
- `0x27` SecurityAccess(安全解鎖)
- `0x31` RoutineControl、`0x34~0x37` 用於刷韌體(配合 bootloader)。
> 一筆 UDS 訊息常超過 8 byte,所以底下會用 **ISO-TP(ISO 15765-2)** 做分段傳輸。能講到 ISO-TP 是加分。

### Q21. XCP 是什麼? 和 UDS 差在哪? ★
**答**:**XCP** 是**量測與標定(calibration)** 協定,開發階段用來「即時讀內部變數、線上調參數」,常配合 MATLAB/Simulink 模型開發。
- **差別**:UDS 偏「**診斷/維修/刷機**」,XCP 偏「**開發期量測與調校**」。兩者都能跑在 CAN 上(XCP 也能跑 Ethernet 等)。

### Q22. CAN 和 CAN-FD 差在哪? ★★
**答**:
- **payload**:CAN 最多 8 byte,**CAN-FD 最多 64 byte**。
- **速率**:CAN-FD 的**資料段可切換到更高速率**(仲裁段仍維持相容速率),整體吞吐高很多。
- **用途**:資料量變大(如刷機、感測器密集資料)時用 CAN-FD。
- 加分:CAN-FD frame 用 **BRS(Bit Rate Switch)** bit 決定資料段要不要加速。

---

## 十、結合「你的作品」的回答(讓你有故事可講)

### Q23. 你做過什麼 CAN 相關的東西? ★★★
**講法範本**(照你實際做的調整):
> 「我用 Nuvoton M480 跑通了 CAN Normal mode 的收發。我在同一塊板上讓 CAN0 當發送、CAN1 當接收,接兩顆 transceiver 和 120Ω 終端組成一條 bus。我設了三個 Message Object 各自過濾 STD/EXT 不同的 ID,驗證硬體過濾確實只收指定 ID。過程中我故意拔終端電阻重現 Bus-Off,觀察 EWARN/BOFF 中斷怎麼觸發,並驗證重新 init 的恢復流程。我也把 polling 和 interrupt 兩種收法都實作過,理解 ISR 要短、要清 pending、共享變數要保護。這些我整理成 GitHub 上的筆記和 log 分析報告。」

這段把 **frame 結構、Message Object 過濾、Bus-Off、中斷、硬體 bring-up、工具與報告** 一次帶到,正好覆蓋 JD 的核心與多個加分點。

---

## 快速複習:必背 10 句
1. CAN = 多主機、差動、廣播,用 ID 標示資料而非位址。
2. 兩端各 120Ω 終端電阻,吸收反射,漏接會 Bus-Off。
3. STD = 11-bit、EXT = 29-bit;傳統 CAN payload 最多 8 byte,CAN-FD 64。
4. 仲裁:顯性蓋隱性,ID 數字小者優先,非破壞性。
5. bit timing 要看取樣點(75~87.5%),全 bus 節點要一致。
6. 錯誤計數 TEC/REC → Active / Passive / Bus-Off。
7. Bus-Off 恢復 = 重新進出 init,歸零計數。
8. 只有一個節點沒人 ACK 會 Bus-Off。
9. Normal mode = 32 個 Message Object 硬體過濾;Basic mode 不過濾。
10. UDS = 診斷、XCP = 量測標定,兩者都疊在 CAN 之上。
