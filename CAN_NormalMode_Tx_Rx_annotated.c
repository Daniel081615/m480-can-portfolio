/******************************************************************************
 * 檔案：CAN_NormalMode_Tx_Rx_annotated.c
 * 來源：M480BSP StdDriver/CAN_NormalMode_Tx_Rx/main.c 的「中文註解學習版」
 * 用途：CAN 實作學習筆記（面試作品集用），原始 sample 不動，這份專供研讀。
 *
 * 這支程式做什麼？
 *   在「同一塊 M480」上，用 CAN0 當發送端、CAN1 當接收端，兩者接到同一條
 *   CAN bus（需外接兩顆 transceiver + 120Ω 終端電阻）。CAN0 送 3 筆訊息，
 *   CAN1 用 Message Object 過濾後收下來，並從 UART0 印出結果。
 *
 *   ┌────── 看程式的順序（先讀 main()，再回頭看各函式）──────┐
 *   main() → SYS_Init() → CAN_Open() → SetRxMsg(收方先設過濾)
 *          → Tx(送) → WaitRxMsg(等收) → IRQHandler(中斷處理)
 *   └──────────────────────────────────────────────────────┘
 *****************************************************************************/
#include <stdio.h>
#include "NuMicro.h"   // Nuvoton 統一標頭，會把 M480 的暫存器定義、CAN driver 都含進來

/*---------------------------------------------------------------------------------------------------------*/
/* 全域變數                                                                                                 */
/*---------------------------------------------------------------------------------------------------------*/
/* 【觀念】CAN 一筆訊息(frame)在 driver 裡用這個結構表示，是整支程式最重要的資料結構：
 *   STR_CANMSG_T {
 *       uint32_t  FrameType;  // 資料框 CAN_DATA_FRAME / 遙控框 CAN_REMOTE_FRAME
 *       uint32_t  IdType;     // CAN_STD_ID(11-bit) 或 CAN_EXT_ID(29-bit)
 *       uint32_t  Id;         // 訊息 ID（仲裁用，數字越小優先權越高）
 *       uint8_t   DLC;        // Data Length Code，資料位元組數 0~8
 *       uint8_t   Data[8];    // 最多 8 bytes 資料（傳統 CAN 上限就是 8）
 *   }
 * 【面試】「CAN 一個 frame 最多帶幾 byte？」→ 傳統 CAN 8 bytes；CAN-FD 才到 64 bytes。
 */
STR_CANMSG_T rrMsg;   // rr = receive，收到的訊息暫存在這裡

void CAN_ShowMsg(STR_CANMSG_T* Msg);

/*---------------------------------------------------------------------------------------------------------*/
/* 中斷事件的「訊息層」處理：判斷是哪一個 Message Object 收到資料                                            */
/*---------------------------------------------------------------------------------------------------------*/
/* 【觀念】Normal mode 有 32 個 Message Object（編號 0~31）。每個可獨立設定要收哪個 ID。
 *         收到資料時，硬體在 IIDR 暫存器放「Message Object 編號 + 1」。
 *   參數 u32IIDR = 觸發的 Object 編號+1，所以：
 *       u32IIDR==1     → 是 MSG(0)
 *       u32IIDR==5+1   → 是 MSG(5)
 *       u32IIDR==31+1  → 是 MSG(31)
 */
void CAN_MsgInterrupt(CAN_T *tCAN, uint32_t u32IIDR)
{
    if(u32IIDR==1)
    {
        printf("Msg-0 INT and Callback\n");
        CAN_Receive(tCAN, 0,&rrMsg);   // 從 Message Object 0 的 RAM 把資料搬到 rrMsg
        CAN_ShowMsg(&rrMsg);           // 印出來
    }
    if(u32IIDR==5+1)
    {
        printf("Msg-5 INT and Callback \n");
        CAN_Receive(tCAN, 5,&rrMsg);
        CAN_ShowMsg(&rrMsg);
    }
    if(u32IIDR==31+1)
    {
        printf("Msg-31 INT and Callback \n");
        CAN_Receive(tCAN, 31,&rrMsg);
        CAN_ShowMsg(&rrMsg);
    }
}


/**
  * @brief  CAN0 的中斷服務常式 (ISR)。
  * 【JD】對應「interrupt」「通訊狀態」考點。CAN 中斷分兩大類：
  *        (1) 狀態/錯誤中斷（IIDR == 0x8000）
  *        (2) 訊息中斷（IIDR 為某個 Object 編號+1）
  */
void CAN0_IRQHandler(void)
{
    uint32_t u8IIDRstatus;

    u8IIDRstatus = CAN0->IIDR;   // 一進中斷先讀 IIDR，判斷中斷來源

    if(u8IIDRstatus == 0x00008000)        /* 0x8000 = 狀態改變/錯誤中斷 */
    {
        /**************************/
        /* 狀態改變中斷            */
        /**************************/
        if(CAN0->STATUS & CAN_STATUS_RXOK_Msk)
        {
            CAN0->STATUS &= ~CAN_STATUS_RXOK_Msk;   /* 寫 0 清掉「收成功」旗標 */
            printf("RX OK INT\n") ;
        }

        if(CAN0->STATUS & CAN_STATUS_TXOK_Msk)
        {
            CAN0->STATUS &= ~CAN_STATUS_TXOK_Msk;    /* 寫 0 清掉「送成功」旗標 */
            printf("TX OK INT\n") ;
        }

        /**************************/
        /* 錯誤狀態中斷            */
        /**************************/
        /* 【面試★】CAN 的錯誤計數與狀態機，非常常考：
         *   每個節點有 TEC(送錯計數)、REC(收錯計數)。
         *   - Error-Active（正常）：計數 < 96
         *   - Error-Warning：計數 ≥ 96，硬體發 EWARN 中斷提醒（只是警告，還能通訊）
         *   - Error-Passive：計數 ≥ 128
         *   - Bus-Off：TEC ≥ 256，節點被強制「下線」，不能再上 bus
         */
        if(CAN0->STATUS & CAN_STATUS_EWARN_Msk)
        {
            printf("EWARN INT\n") ;   // 錯誤警告：bus 上錯誤變多了
        }

        if(CAN0->STATUS & CAN_STATUS_BOFF_Msk)
        {
            printf("BOFF INT\n") ;

            /* 【面試★★】Bus-Off 怎麼恢復？標準做法是「重新進入 init 再退出」，
             *  讓硬體重新同步、把錯誤計數歸零，重新上線。下面三行就是做這件事：
             *    1) 設 INIT + CCE 進入設定模式
             *    2) 清掉 INIT/CCE 退出
             *    3) 等 INIT 真的清掉（硬體完成）
             */
            CAN0->CON = (CAN_CON_INIT_Msk | CAN_CON_CCE_Msk);
            CAN0->CON &= (~(CAN_CON_INIT_Msk | CAN_CON_CCE_Msk));
            while(CAN0->CON & CAN_CON_INIT_Msk);   // 等待退出 init 完成
        }
    }
    else if (u8IIDRstatus!=0)   // IIDR != 0 且 != 0x8000 → 是「某個 Message Object 收到資料」
    {
        printf("=> Interrupt Pointer = %d\n",CAN0->IIDR -1);   // -1 還原成 Object 編號

        CAN_MsgInterrupt(CAN0, u8IIDRstatus);                  // 交給訊息層處理

        CAN_CLR_INT_PENDING_BIT(CAN0, ((CAN0->IIDR) -1));      /* 清掉該 Object 的中斷 pending，否則會一直觸發 */
    }
    else if(CAN0->WU_STATUS == 1)   // Wake-Up：低功耗時被 bus 活動喚醒
    {
        printf("Wake up\n");
        CAN0->WU_STATUS = 0;                       /* 寫 0 清除喚醒旗標 */
    }
}

/**
  * @brief  CAN1 的中斷服務常式 (ISR)。
  * 【觀念】內容跟 CAN0_IRQHandler 幾乎一模一樣，只是把所有 CAN0 換成 CAN1。
  *         本範例 CAN1 當「接收端」，所以實際會跑進來的是訊息中斷那段。
  */
void CAN1_IRQHandler(void)
{
    uint32_t u8IIDRstatus;

    u8IIDRstatus = CAN1->IIDR;

    if(u8IIDRstatus == 0x00008000)        /* 狀態/錯誤中斷 */
    {
        if(CAN1->STATUS & CAN_STATUS_RXOK_Msk)
        {
            CAN1->STATUS &= ~CAN_STATUS_RXOK_Msk;
            printf("RX OK INT\n") ;
        }

        if(CAN1->STATUS & CAN_STATUS_TXOK_Msk)
        {
            CAN1->STATUS &= ~CAN_STATUS_TXOK_Msk;
            printf("TX OK INT\n") ;
        }

        if(CAN1->STATUS & CAN_STATUS_EWARN_Msk)
        {
            printf("EWARN INT\n") ;
        }

        if(CAN1->STATUS & CAN_STATUS_BOFF_Msk)
        {
            printf("BOFF INT\n") ;
            /* Bus-Off 恢復：重新 init（同 CAN0 的說明） */
            CAN1->CON = (CAN_CON_INIT_Msk | CAN_CON_CCE_Msk);
            CAN1->CON &= (~(CAN_CON_INIT_Msk | CAN_CON_CCE_Msk));
            while(CAN1->CON & CAN_CON_INIT_Msk);
        }
    }
    else if (u8IIDRstatus!=0)   // 訊息中斷
    {
        printf("=> Interrupt Pointer = %d\n",u8IIDRstatus -1);

        CAN_MsgInterrupt(CAN1, u8IIDRstatus);

        CAN_CLR_INT_PENDING_BIT(CAN1, (u8IIDRstatus -1));      /* 清中斷 pending */
        /* 【小技巧】這裡用先前讀進來的 u8IIDRstatus，而不是再讀一次 CAN1->IIDR。
         *  因為 IIDR 是會變動的硬體暫存器，重讀可能拿到不同值（若同時有別的 Object 觸發），
         *  用「進中斷當下的快照」比較安全。原始 CAN0 版用重讀，這裡示範了較好的寫法。*/
    }
    else if(CAN1->WU_STATUS == 1)
    {
        printf("Wake up\n");
        CAN1->WU_STATUS = 0;
    }
}


/* 【JD】系統初始化：時脈 + 腳位(GPIO multi-function)。這段是「周邊控制 / bring-up」的基本功。 */
void SYS_Init(void)
{
    /* 解鎖受保護暫存器（改時脈/重置等關鍵設定前必做） */
    SYS_UnlockReg();

    /* XT1_OUT(PF.2)、XT1_IN(PF.3) 設為輸入，準備接外部晶振 */
    PF->MODE &= ~(GPIO_MODE_MODE2_Msk | GPIO_MODE_MODE3_Msk);

    CLK->PWRCTL |= CLK_PWRCTL_HXTEN_Msk;            // 啟用外部高速晶振 HXT(12MHz)
    CLK_WaitClockReady(CLK_STATUS_HXTSTB_Msk);      // 等晶振穩定（STB = stable）

    /* 把系統核心時脈拉到 192MHz（透過 PLL） */
    CLK_SetCoreClock(192000000);
    CLK->PCLKDIV = (CLK_PCLKDIV_APB0DIV_DIV2 | CLK_PCLKDIV_APB1DIV_DIV2); // APB 匯流排時脈除以 2

    // 開周邊時脈：Timer0、UART0（CAN 的時脈在 CAN_Init() 才開）
    CLK->APBCLK0 |= CLK_APBCLK0_TMR0CKEN_Msk;
    CLK->APBCLK0 |= CLK_APBCLK0_UART0CKEN_Msk;

    /* UART0 時脈來源選外部晶振 */
    CLK->CLKSEL1 &= ~CLK_CLKSEL1_UART0SEL_Msk;
    CLK->CLKSEL1 |= (0x0 << CLK_CLKSEL1_UART0SEL_Pos);

    /* 【JD bit operation 範例】把腳位設成特定功能的標準三步：
     *   1) 用 &= ~Msk 把該腳位的功能欄位清 0
     *   2) 用 |= 功能巨集把要的功能填進去
     *  下面把 PB.12/PB.13 設成 UART0 的 RX/TX： */
    SYS->GPB_MFPH &= ~(SYS_GPB_MFPH_PB12MFP_Msk | SYS_GPB_MFPH_PB13MFP_Msk);
    SYS->GPB_MFPH |= (SYS_GPB_MFPH_PB12MFP_UART0_RXD | SYS_GPB_MFPH_PB13MFP_UART0_TXD);

    /* 把 PA.4/PA.5 設成 CAN0 的 RXD/TXD */
    SYS->GPA_MFPL = (SYS->GPA_MFPL & ~(SYS_GPA_MFPL_PA4MFP_Msk | SYS_GPA_MFPL_PA5MFP_Msk)) |
                    (SYS_GPA_MFPL_PA4MFP_CAN0_RXD | SYS_GPA_MFPL_PA5MFP_CAN0_TXD);

    /* 把 PE.6/PE.7 設成 CAN1 的 RXD/TXD */
    SYS->GPE_MFPL = (SYS->GPE_MFPL & ~(SYS_GPE_MFPL_PE6MFP_Msk | SYS_GPE_MFPL_PE7MFP_Msk)) |
                    (SYS_GPE_MFPL_PE6MFP_CAN1_RXD | SYS_GPE_MFPL_PE7MFP_CAN1_TXD);
    /* 【重要】MCU 腳位輸出的是「邏輯電平 TX/RX」，不是 CAN bus 的差動訊號 CAN_H/CAN_L。
     *  中間一定要接一顆 CAN transceiver(如 TJA1050/SN65HVD230) 才會變成 bus 上的差動電壓。*/

    /* 重新鎖回受保護暫存器 */
    SYS_LockReg();
}

void UART0_Init()
{
    UART_Open(UART0, 115200);   // UART0 設 115200 8N1，當作 printf 的輸出口（debug log）
}


/**
  * @brief  開 CAN 的周邊時脈（這支只開 clock，真正的模式/速率在 main() 的 CAN_Open()）
  */
void CAN_Init(CAN_T  *tCAN)
{
    if(tCAN == CAN0)
    {
        CLK->APBCLK0 |= CLK_APBCLK0_CAN0CKEN_Msk;   // 開 CAN0 時脈
    }
    else if(tCAN == CAN1)
    {
        CLK->APBCLK0 |= CLK_APBCLK0_CAN1CKEN_Msk;   // 開 CAN1 時脈
    }
}

/**
  * @brief  關閉並重置 CAN（本範例沒用到，留作參考）
  */
void CAN_STOP(CAN_T  *tCAN)
{
    if(tCAN == CAN0)
    {
        /* 重置 CAN0 再關時脈：先拉 reset 再放開，最後關 clock */
        SYS->IPRST1 |= SYS_IPRST1_CAN0RST_Msk;
        SYS->IPRST1 &= ~SYS_IPRST1_CAN0RST_Msk;
        CLK->APBCLK0 &= ~CLK_APBCLK0_CAN0CKEN_Msk;
    }
    else if(tCAN == CAN1)
    {
        SYS->IPRST1 |= SYS_IPRST1_CAN1RST_Msk;
        SYS->IPRST1 &= ~SYS_IPRST1_CAN1RST_Msk;
        CLK->APBCLK0 &= ~CLK_APBCLK0_CAN1CKEN_Msk;
    }
}

/*----------------------------------------------------------------------------*/
/*  接線說明（程式啟動時會印出這張 ASCII 圖）                                  */
/*----------------------------------------------------------------------------*/
/* 【硬體 bring-up 重點】兩個 M480 的 CAN 各自接一顆 transceiver，兩顆 transceiver
 *  的 CAN_H 對 CAN_H、CAN_L 對 CAN_L 接成同一條 bus，bus 兩端各接一顆 120Ω 終端電阻。
 *  少接終端電阻 → 反射 → 收不到/一直錯 → 很可能直接 Bus-Off。這題面試很愛問！*/
void Note_Configure()
{
    printf("\n\n");
    printf("+------------------------------------------------------------------------+\n");
    printf("|  About CAN sample code configure                                       |\n");
    printf("+------------------------------------------------------------------------+\n");
    printf("|   1.CAN_TX and CAN_RX should be connected to your CAN transceiver      |\n");
    printf("|   2.Using two module board and connect to the same CAN BUS             |\n");
    printf("|   3.Check the terminal resistor of bus is connected (120 ohm x2)       |\n");
    printf("|   4.Using UART0 as print message port                                  |\n");
    printf("|  |--------|       |-----------| CANBUS  |-----------|       |--------| |\n");
    printf("|  |        |------>|           |<------->|           |<------|        | |\n");
    printf("|  |        |CAN_TX |   CAN     |  CAN_H  |   CAN     |CAN_TX |        | |\n");
    printf("|  |  M480  |       |Transceiver|         |Transceiver|       |  M480  | |\n");
    printf("|  |        |<------|           |<------->|           |------>|        | |\n");
    printf("|  |        |CAN_RX |           |  CAN_L  |           |CAN_RX |        | |\n");
    printf("|  |--------|       |-----------|         |-----------|       |--------| |\n");
    printf("+------------------------------------------------------------------------+\n");
}


/* 把一筆收到的訊息漂亮印出來：ID、是 STD 還是 EXT、DLC、每個 byte */
void CAN_ShowMsg(STR_CANMSG_T* Msg)
{
    uint8_t i;
    printf("Read ID=%8X, Type=%s, DLC=%d,Data=",Msg->Id,Msg->IdType?"EXT":"STD",Msg->DLC);
    for(i=0; i<Msg->DLC; i++)        // 注意只印 DLC 個 byte，不是固定 8 個
        printf("%02X,",Msg->Data[i]);
    printf("\n\n");
}

/*----------------------------------------------------------------------------*/
/*  發送端：用 Normal mode 送 3 筆訊息（透過 Message RAM）                     */
/*----------------------------------------------------------------------------*/
void Test_NormalMode_Tx(CAN_T *tCAN)
{
    STR_CANMSG_T tMsg;   // t = transmit，要送的訊息
    uint32_t i;

    /* 第 1 筆：標準 11-bit ID */
    tMsg.FrameType= CAN_DATA_FRAME;   // 資料框（要帶資料）
    tMsg.IdType   = CAN_STD_ID;       // 11-bit ID
    tMsg.Id       = 0x7FF;            // 11-bit 的最大值就是 0x7FF
    tMsg.DLC      = 2;                // 帶 2 個 byte
    tMsg.Data[0]  = 7;
    tMsg.Data[1]  = 0xFF;

    /* 【觀念】CAN_Transmit(tCAN, MSG(0), &tMsg)：
     *   把 tMsg 寫進 Message Object 0 的 RAM，並要求硬體把它送上 bus。
     *   回傳 FALSE 代表設定 Object 失敗。MSG(0) 只是把 0 包成 driver 要的格式。*/
    if(CAN_Transmit(tCAN, MSG(0),&tMsg) == FALSE)
    {
        printf("Set Tx Msg Object failed\n");
        return;
    }
    printf("MSG(0).Send STD_ID:0x7FF, Data[07,FF]done\n");

    /* 第 2 筆：延伸 29-bit ID */
    tMsg.FrameType= CAN_DATA_FRAME;
    tMsg.IdType   = CAN_EXT_ID;        // 29-bit ID
    tMsg.Id       = 0x12345;
    tMsg.DLC      = 3;
    tMsg.Data[0]  = 1;
    tMsg.Data[1]  = 0x23;
    tMsg.Data[2]  = 0x45;

    if(CAN_Transmit(tCAN, MSG(1),&tMsg) == FALSE)   // 改用 Message Object 1
    {
        printf("Set Tx Msg Object failed\n");
        return;
    }
    printf("MSG(1).Send EXT:0x12345 ,Data[01,23,45]done\n");

    /* 第 3 筆：另一個 29-bit ID，4 bytes */
    tMsg.FrameType= CAN_DATA_FRAME;
    tMsg.IdType   = CAN_EXT_ID;
    tMsg.Id       = 0x7FF01;
    tMsg.DLC      = 4;
    tMsg.Data[0]  = 0xA1;
    tMsg.Data[1]  = 0xB2;
    tMsg.Data[2]  = 0xC3;
    tMsg.Data[3]  = 0xD4;

    if(CAN_Transmit(tCAN, MSG(3),&tMsg) == FALSE)   // 用 Message Object 3
    {
        printf("Set Tx Msg Object failed\n");
        return;
    }
    printf("MSG(3).Send EXT:0x7FF01 ,Data[A1,B2,C3,D4]done\n");

    for(i=0; i < 10000; i++);   // 【缺點示範】土法煉鋼的延遲，純粹等送完。
                                // 實務/RTOS 不該這樣 busy-wait，應改成等「TXOK」事件或用 timer。

    printf("Trasmit Done!\nCheck the receive host received data\n\n");
}

/*----------------------------------------------------------------------------*/
/*  接收端：設定 3 個 Message Object，各自只收一個指定 ID（硬體過濾）          */
/*----------------------------------------------------------------------------*/
/* 【觀念★ Normal mode 的精華】CAN_SetRxMsg(tCAN, MSG(n), idType, id)：
 *   告訴硬體「Message Object n 專門收這個 id」。bus 上其他 ID 的訊息會被硬體丟掉，
 *   CPU 完全不用理會 → 省 CPU、不漏接。這就是 Basic mode 沒有、車用 ECU 必用的功能。
 *   注意這裡設的 3 個 ID，剛好對應 Tx 送的 3 筆（0x7FF / 0x12345 / 0x7FF01）。*/
void Test_NormalMode_SetRxMsg(CAN_T *tCAN)
{
    if(CAN_SetRxMsg(tCAN, MSG(0),CAN_STD_ID, 0x7FF) == FALSE)      // Object0 收 STD 0x7FF
    {
        printf("Set Rx Msg Object failed\n");
        return;
    }
    if(CAN_SetRxMsg(tCAN, MSG(5),CAN_EXT_ID, 0x12345) == FALSE)    // Object5 收 EXT 0x12345
    {
        printf("Set Rx Msg Object failed\n");
        return;
    }
    if(CAN_SetRxMsg(tCAN, MSG(31),CAN_EXT_ID, 0x7FF01) == FALSE)   // Object31 收 EXT 0x7FF01
    {
        printf("Set Rx Msg Object failed\n");
        return;
    }
}

/* 接收端：等資料進來。提供「輪詢」與「中斷」兩種模式給你比較 */
void Test_NormalMode_WaitRxMsg(CAN_T *tCAN)
{
    /* 改 #if 1 / 0 來切換要測哪一種 */
#if 1
    /* ===== 輪詢 (Polling) 模式 ===== */
    /* 【面試】Polling vs Interrupt 的取捨：
     *   Polling：寫法簡單、時序可預期，但 CPU 一直空轉問 IIDR，浪費效能、會卡住其他事。
     *   Interrupt：有資料才打斷 CPU，效率高、不阻塞，但要小心 ISR 要短、共享變數要保護。
     *   下面這個 while 就是典型的「busy-wait」，RTOS 化時要改成 queue 等事件。*/
    while(1)
    {
        while(tCAN->IIDR ==0);                  // 卡在這裡直到有 Object 觸發（IIDR 變非 0）
        CAN_Receive(tCAN, tCAN->IIDR -1, &rrMsg);  // -1 還原成 Object 編號，把資料收下來
        CAN_ShowMsg(&rrMsg);
    }
#else
    /* ===== 中斷 (Interrupt) 模式 ===== */
    CAN_EnableInt(tCAN, CAN_CON_IE_Msk);                       // 開 CAN 中斷致能
    NVIC_SetPriority(CAN1_IRQn, (1<<__NVIC_PRIO_BITS) - 2);    // 設 NVIC 優先權（數字大=低優先）
    NVIC_EnableIRQ(CAN1_IRQn);                                 // 開 NVIC 對應的 IRQ
    /* 開完中斷後，CPU 可以去做別的事；資料來了會自動跳進 CAN1_IRQHandler() */
    printf("Enter any key to exit\n");
    getchar();
#endif
}

/* ========================= 程式進入點，先看這裡 ========================= */
int main()
{
    SYS_Init();      // 1. 設時脈 + CAN/UART 腳位
    UART0_Init();    // 2. 開 UART0 當 debug log 輸出

    /* 3. 開 CAN0、CAN1 的周邊時脈 */
    CAN_Init(CAN0);
    CAN_Init(CAN1);

    Note_Configure();   // 印接線提示圖

    /* 4. 開 CAN：500 kbps、Normal 模式
     * 【面試】500k 是車用最常見速率之一。CAN_Open 內部會去算 bit timing
     *  (BRP 預除頻、TSEG1/TSEG2、SJW)，讓「取樣點 sample point」落在正確位置。
     *  兩個節點 bit timing 不一致就會通訊失敗。*/
    CAN_Open(CAN0,  500000, CAN_NORMAL_MODE);
    CAN_Open(CAN1,  500000, CAN_NORMAL_MODE);

    printf("\n+-------------------------------------------------+\n");
    printf("|  Nuvoton CAN BUS DRIVER DEMO                      |\n");
    printf("|  Transmit/Receive a message by normal mode        |\n");
    printf("+-------------------------------------------------+\n");
    printf("Press any key to continue ...\n\n");
    getchar();   // 等你按鍵才開始（方便先打開 log）

    /* 5. 【順序很重要】接收端 CAN1 要先設好過濾，才不會漏接 */
    Test_NormalMode_SetRxMsg(CAN1);

    /* 6. 發送端 CAN0 送出 3 筆訊息 */
    Test_NormalMode_Tx(CAN0);

    /* 7. 接收端 CAN1 等著把訊息收下來並印出 */
    Test_NormalMode_WaitRxMsg(CAN1);

    while(1) ;   // 跑不到這裡（上面 polling 是無窮迴圈）；中斷模式時 CPU 會停在這等中斷
}

/*** (C) COPYRIGHT 2016 Nuvoton Technology Corp. — 註解為學習用，非原廠內容 ***/
