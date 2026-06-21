/******************************************************************************
 * dash_actor.h — 「儀表板 Actor」範例
 *
 * 把前面三塊組成一個完整可跑的小系統：
 *   can_signal（解碼）+ can_rx_buffer（信箱）+ 本檔（actor 外殼）
 *
 * Actor 三要素（對應 RTOS-Ready 規則）：
 *   ① 私有狀態：全部放在 DashActor_t，沒有 file-scope global → 可複製多份。
 *   ② 信箱：自帶一個 CAN_RingBuf_t，別人只能 Dash_Post() 投訊息，不直接改狀態。
 *   ③ 一個非阻塞 step：Dash_Step(pCtx, u32BlockMs)，bare-metal 與 RTOS 共用。
 *****************************************************************************/
#ifndef DASH_ACTOR_H
#define DASH_ACTOR_H

#include <stdint.h>
#include "can_frame.h"
#include "can_rx_buffer.h"

/* 這個 actor 關心的 CAN ID */
#define DASH_ID_SPEED  0x100u   /* 車速 */
#define DASH_ID_GEAR   0x101u   /* 檔位 */
#define DASH_ID_TEMP   0x200u   /* 水溫 */

typedef struct
{
    CAN_RingBuf_t inbox;         /* ① 信箱（收件匣） */

    /* ② 私有狀態（解碼後的最新工程值） */
    double   dSpeedKph;
    uint8_t  u8Gear;
    double   dTempC;

    /* 觀測用計數 */
    uint32_t u32Processed;       /* 處理過的有效訊息數 */
    uint32_t u32Unknown;         /* 收到不認得的 ID 次數 */
} DashActor_t;

void Dash_Init(DashActor_t *pCtx);

/* 生產者（ISR/router）把一筆 frame 投進信箱；回傳 1=成功、0=信箱滿 */
int  Dash_Post(DashActor_t *pCtx, const CAN_Frame_t *pFrame);

/* ③ 非阻塞單步：清空信箱、解碼、更新私有狀態。
 *    u32BlockMs==0 → 立即返回（bare-metal super-loop）
 *    u32BlockMs >0 → RTOS 可阻塞等 queue（此 PC 範例不實際阻塞） */
void Dash_Step(DashActor_t *pCtx, uint32_t u32BlockMs);

#endif /* DASH_ACTOR_H */
