/******************************************************************************
 * can_mask.c — CAN 接收遮罩計算器實作
 *
 * 核心想法（純位元運算）：
 *   兩端 ID 用 XOR 找出「哪些位元會變動」(diff = low ^ high)。
 *   diff 的最高位 hb 以下全部設為「不管」，才能同時涵蓋 low 與 high。
 *   這會得到「包含該範圍的最小、對齊的 2 次方區塊」。
 *****************************************************************************/
#include "can_mask.h"

/* 回傳 u32Val 的最高設定位元位置（0-based）；u32Val==0 時回傳 -1 */
static int8_t HighestBit(uint32_t u32Val)
{
    int8_t i8Bit = -1;
    while (u32Val != 0u)
    {
        i8Bit++;
        u32Val >>= 1;
    }
    return i8Bit;
}

void CAN_MaskCalc(uint8_t u8IsExt, uint32_t u32IdLow, uint32_t u32IdHigh,
                  CAN_MaskFilter_t *pOut)
{
    uint8_t  u8Width   = (u8IsExt != 0u) ? 29u : 11u;
    uint32_t u32Full   = (u8Width >= 32u) ? 0xFFFFFFFFu : (((uint32_t)1u << u8Width) - 1u);
    uint32_t u32Diff;
    int8_t   i8Hb;
    uint32_t u32DontCare;

    /* 順序顛倒就交換，並夾到 ID 寬度內 */
    if (u32IdLow > u32IdHigh)
    {
        uint32_t u32Tmp = u32IdLow;
        u32IdLow  = u32IdHigh;
        u32IdHigh = u32Tmp;
    }
    u32IdLow  &= u32Full;
    u32IdHigh &= u32Full;

    u32Diff = u32IdLow ^ u32IdHigh;          /* 哪些位元在範圍內會變動 */
    i8Hb    = HighestBit(u32Diff);

    if (i8Hb < 0)
    {
        u32DontCare = 0u;                    /* low == high：單一 ID，精準比對 */
    }
    else
    {
        u32DontCare = ((uint32_t)1u << (i8Hb + 1)) - 1u;   /* 最高變動位以下全放行 */
    }

    pOut->u32Mask     = u32Full & ~u32DontCare;            /* bit=1 比對、bit=0 不管 */
    pOut->u32FilterId = u32IdLow & pOut->u32Mask;          /* 對齊到 mask 邊界 */
    pOut->u32CoverLow  = pOut->u32FilterId;
    pOut->u32CoverHigh = pOut->u32FilterId | u32DontCare;
    pOut->u8Exact = ((pOut->u32CoverLow == u32IdLow) &&
                     (pOut->u32CoverHigh == u32IdHigh)) ? 1u : 0u;
}

int CAN_MaskAccepts(uint32_t u32FilterId, uint32_t u32Mask, uint32_t u32Id)
{
    /* 只看「要比對」的位元(mask=1)是否相等；不管的位元被 mask 清掉 */
    return (((u32Id ^ u32FilterId) & u32Mask) == 0u) ? 1 : 0;
}

uint32_t CAN_MaskToReg(uint8_t u8IsExt, uint32_t u32Mask)
{
    if (u8IsExt != 0u)
    {
        return u32Mask;          /* 延伸 ID：CAN_EXT_ID_MASK(x) = x */
    }
    return (u32Mask << 18);      /* 標準 ID：CAN_STD_ID_MASK(x) = x << 18 */
}
