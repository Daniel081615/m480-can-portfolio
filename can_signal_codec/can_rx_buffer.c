/******************************************************************************
 * can_rx_buffer.c — state(覆蓋式) 與 event(環形佇列) 兩種收訊緩衝
 *
 * SPSC 安全性說明：
 *   生產者只寫 u32Head、消費者只寫 u32Tail，兩者各讀對方的指標。
 *   在單核 Cortex-M 上對齊的 32-bit 讀寫是原子的，故不需關中斷或加鎖。
 *****************************************************************************/
#include "can_rx_buffer.h"

/*--------------------------------------------------------------------------*/
/* 狀態：覆蓋式單格                                                          */
/*--------------------------------------------------------------------------*/
void CAN_MailboxInit(CAN_Mailbox_t *pBox)
{
    pBox->u8New         = 0u;
    pBox->u32Overwrites = 0u;
}

void CAN_MailboxPut(CAN_Mailbox_t *pBox, const CAN_Frame_t *pFrame)
{
    /* 舊值還沒被讀就又來新值 → 記一次覆蓋（資訊沒丟，因為我們只要最新） */
    if (pBox->u8New != 0u)
    {
        pBox->u32Overwrites++;
    }
    pBox->tLatest = *pFrame;
    pBox->u8New   = 1u;        /* 最後才設旗標，消費者看到時資料已就緒 */
}

int CAN_MailboxGet(CAN_Mailbox_t *pBox, CAN_Frame_t *pOut)
{
    if (pBox->u8New == 0u)
    {
        return 0;             /* 沒有新值 */
    }
    *pOut       = pBox->tLatest;
    pBox->u8New = 0u;
    return 1;
}

/*--------------------------------------------------------------------------*/
/* 事件：SPSC 環形佇列                                                       */
/*--------------------------------------------------------------------------*/
void CAN_RingInit(CAN_RingBuf_t *pRb)
{
    pRb->u32Head    = 0u;
    pRb->u32Tail    = 0u;
    pRb->u32Overrun = 0u;
}

int CAN_RingPush(CAN_RingBuf_t *pRb, const CAN_Frame_t *pFrame)
{
    uint32_t u32Next = (pRb->u32Head + 1u) & (CAN_RB_SIZE - 1u);

    if (u32Next == pRb->u32Tail)
    {
        pRb->u32Overrun++;    /* 滿了：明確丟棄並計數，不靜默壞掉 */
        return 0;
    }
    pRb->atBuf[pRb->u32Head] = *pFrame;
    pRb->u32Head             = u32Next;   /* 寫完資料才推進 head */
    return 1;
}

int CAN_RingPop(CAN_RingBuf_t *pRb, CAN_Frame_t *pOut)
{
    if (pRb->u32Tail == pRb->u32Head)
    {
        return 0;             /* 空 */
    }
    *pOut        = pRb->atBuf[pRb->u32Tail];
    pRb->u32Tail = (pRb->u32Tail + 1u) & (CAN_RB_SIZE - 1u);
    return 1;
}

uint32_t CAN_RingCount(const CAN_RingBuf_t *pRb)
{
    return (pRb->u32Head - pRb->u32Tail) & (CAN_RB_SIZE - 1u);
}
