/******************************************************************************
 * can_signal.c — CAN 訊號編解碼實作（little-endian / Intel）
 *
 * 作法刻意用「逐位元搬移」而非花俏的位移運算：
 *   優點是怎麼跨 byte 邊界都不會錯，且一眼就看懂在做什麼（可讀性 > 取巧）。
 *   若要更快，可改成 byte-wise 遮罩，但對 CAN 8 byte 的量級沒必要。
 *****************************************************************************/
#include "can_signal.h"
#include <math.h>   /* llround */

/* scale 為 0 時視為 1，避免除以 0（呼叫端忘了設時的保護） */
static double SignalScale(const CAN_Signal_t *pSig)
{
    if (pSig->dScale == 0.0)
    {
        return 1.0;
    }
    return pSig->dScale;
}

void CAN_SignalPackRaw(uint8_t *pau8Data, const CAN_Signal_t *pSig, uint64_t u64Raw)
{
    uint8_t u8i;

    for (u8i = 0; u8i < pSig->u8BitLen; u8i++)
    {
        uint8_t u8Pos   = (uint8_t)(pSig->u8StartBit + u8i);   /* 在整個資料區裡的位元位置 */
        uint8_t u8Byte  = (uint8_t)(u8Pos >> 3);               /* 位於第幾個 byte（/8）     */
        uint8_t u8Off   = (uint8_t)(u8Pos & 0x7);              /* byte 內第幾個 bit（%8）   */
        uint8_t u8Bit   = (uint8_t)((u64Raw >> u8i) & 0x1u);   /* 取 raw 的第 u8i 個 bit    */

        if (u8Bit != 0)
        {
            pau8Data[u8Byte] |= (uint8_t)(1u << u8Off);        /* 該 bit 設 1 */
        }
        else
        {
            pau8Data[u8Byte] &= (uint8_t)~(1u << u8Off);       /* 該 bit 清 0 */
        }
    }
}

uint64_t CAN_SignalUnpackRaw(const uint8_t *pau8Data, const CAN_Signal_t *pSig)
{
    uint64_t u64Raw = 0;
    uint8_t  u8i;

    for (u8i = 0; u8i < pSig->u8BitLen; u8i++)
    {
        uint8_t u8Pos  = (uint8_t)(pSig->u8StartBit + u8i);
        uint8_t u8Byte = (uint8_t)(u8Pos >> 3);
        uint8_t u8Off  = (uint8_t)(u8Pos & 0x7);

        if ((pau8Data[u8Byte] & (uint8_t)(1u << u8Off)) != 0)
        {
            u64Raw |= ((uint64_t)1u << u8i);                   /* 把該 bit 收進 raw 第 u8i 位 */
        }
    }

    /* 有號數：若最高位(bitLen-1)為 1，做符號延伸把高位補滿 1 */
    if (pSig->u8Signed != 0 && pSig->u8BitLen < 64)
    {
        uint64_t u64SignBit = ((uint64_t)1u << (pSig->u8BitLen - 1));
        if ((u64Raw & u64SignBit) != 0)
        {
            u64Raw |= (~(uint64_t)0 << pSig->u8BitLen);
        }
    }

    return u64Raw;
}

double CAN_SignalRawToPhys(const CAN_Signal_t *pSig, uint64_t u64Raw)
{
    if (pSig->u8Signed != 0)
    {
        /* u64Raw 已由 UnpackRaw 做過符號延伸，可安全轉成有號 */
        return (double)(int64_t)u64Raw * SignalScale(pSig) + pSig->dOffset;
    }
    return (double)u64Raw * SignalScale(pSig) + pSig->dOffset;
}

uint64_t CAN_SignalPhysToRaw(const CAN_Signal_t *pSig, double dPhys)
{
    double dRaw = (dPhys - pSig->dOffset) / SignalScale(pSig);

    if (pSig->u8Signed != 0)
    {
        return (uint64_t)(int64_t)llround(dRaw);
    }
    return (uint64_t)llround(dRaw);
}
