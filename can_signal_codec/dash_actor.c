/******************************************************************************
 * dash_actor.c — 儀表板 Actor 實作
 *
 * Dash_Step 就是這個 actor 的「業務邏輯」：把信箱裡的 frame 一筆筆取出，
 * 依 ID 用對應的訊號定義解碼，更新自己的私有狀態。
 * 這段邏輯 bare-metal 與 RTOS 完全相同，差別只在 step 怎麼被呼叫。
 *****************************************************************************/
#include "dash_actor.h"
#include "can_signal.h"

/* 各訊號在自己 frame 內的定義（皆從 bit0 起） */
static const CAN_Signal_t s_sigSpeed = { 0u, 16u, 0u, 0.01, 0.0 };   /* 0.01 km/h */
static const CAN_Signal_t s_sigGear  = { 0u,  4u, 0u, 1.0,  0.0 };   /* 0~15 */
static const CAN_Signal_t s_sigTemp  = { 0u,  8u, 0u, 1.0, -40.0 };  /* 無號, offset -40°C(範圍 -40~215,OBD-II 經典編碼) */

void Dash_Init(DashActor_t *pCtx)
{
    CAN_RingInit(&pCtx->inbox);
    pCtx->dSpeedKph    = 0.0;
    pCtx->u8Gear       = 0u;
    pCtx->dTempC       = 0.0;
    pCtx->u32Processed = 0u;
    pCtx->u32Unknown   = 0u;
}

int Dash_Post(DashActor_t *pCtx, const CAN_Frame_t *pFrame)
{
    return CAN_RingPush(&pCtx->inbox, pFrame);
}

void Dash_Step(DashActor_t *pCtx, uint32_t u32BlockMs)
{
    CAN_Frame_t tMsg;

    (void)u32BlockMs;   /* PC 範例不實際阻塞；RTOS port 時用來決定 queue 等待時間 */

    while (CAN_RingPop(&pCtx->inbox, &tMsg) != 0)
    {
        if (tMsg.u32Id == DASH_ID_SPEED)
        {
            pCtx->dSpeedKph = CAN_SignalRawToPhys(&s_sigSpeed,
                                  CAN_SignalUnpackRaw(tMsg.au8Data, &s_sigSpeed));
            pCtx->u32Processed++;
        }
        else if (tMsg.u32Id == DASH_ID_GEAR)
        {
            pCtx->u8Gear = (uint8_t)CAN_SignalUnpackRaw(tMsg.au8Data, &s_sigGear);
            pCtx->u32Processed++;
        }
        else if (tMsg.u32Id == DASH_ID_TEMP)
        {
            pCtx->dTempC = CAN_SignalRawToPhys(&s_sigTemp,
                               CAN_SignalUnpackRaw(tMsg.au8Data, &s_sigTemp));
            pCtx->u32Processed++;
        }
        else
        {
            pCtx->u32Unknown++;     /* 不認得的 ID：計數,不影響狀態 */
        }
    }
}
