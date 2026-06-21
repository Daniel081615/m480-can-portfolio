/******************************************************************************
 * can_rx_buffer.h — CAN 收訊緩衝的兩種策略（state vs event）
 *
 * 對應「處理不及怎麼辦」的核心設計決策：先分這筆訊息是
 *   狀態(State)：只要最新值     → 覆蓋式單格 CAN_Mailbox_t（永遠沒有 backlog）
 *   事件(Event)：每一筆都要     → SPSC 環形佇列 CAN_RingBuf_t（保序、滿了計數丟棄）
 *
 * 兩者都設計成「單生產者(ISR) / 單消費者(主迴圈或 task)」，在 Cortex-M 上
 * 不需關中斷即可安全使用；上 RTOS 時可分別對應 OSAL 的最新值旗標 / queue。
 *****************************************************************************/
#ifndef CAN_RX_BUFFER_H
#define CAN_RX_BUFFER_H

#include <stdint.h>
#include "can_frame.h"

/*--------------------------------------------------------------------------*/
/* 狀態訊號：覆蓋式單格，只留最新值                                          */
/*--------------------------------------------------------------------------*/
typedef struct
{
    CAN_Frame_t      tLatest;        /* 最新一筆                         */
    volatile uint8_t u8New;          /* 1 = 有「未讀」的新值             */
    uint32_t         u32Overwrites;  /* 舊值未讀就被蓋掉的次數（觀測用） */
} CAN_Mailbox_t;

void CAN_MailboxInit(CAN_Mailbox_t *pBox);
void CAN_MailboxPut(CAN_Mailbox_t *pBox, const CAN_Frame_t *pFrame);  /* 生產者(ISR) */
int  CAN_MailboxGet(CAN_Mailbox_t *pBox, CAN_Frame_t *pOut);          /* 消費者：1=有新值 */

/*--------------------------------------------------------------------------*/
/* 事件訊號：SPSC 環形佇列，保序；滿了計數丟棄（drop-newest）               */
/*--------------------------------------------------------------------------*/
#define CAN_RB_SIZE 8u   /* 必須是 2 的次方；可用容量為 SIZE-1 */

typedef struct
{
    CAN_Frame_t       atBuf[CAN_RB_SIZE];
    volatile uint32_t u32Head;       /* 只有生產者寫 */
    volatile uint32_t u32Tail;       /* 只有消費者寫 */
    uint32_t          u32Overrun;    /* 因滿而丟棄的次數 */
} CAN_RingBuf_t;

void     CAN_RingInit(CAN_RingBuf_t *pRb);
int      CAN_RingPush(CAN_RingBuf_t *pRb, const CAN_Frame_t *pFrame); /* 1=成功，0=滿(已計 overrun) */
int      CAN_RingPop(CAN_RingBuf_t *pRb, CAN_Frame_t *pOut);          /* 1=取到，0=空 */
uint32_t CAN_RingCount(const CAN_RingBuf_t *pRb);

#endif /* CAN_RX_BUFFER_H */
