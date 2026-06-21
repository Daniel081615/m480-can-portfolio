/******************************************************************************
 * can_mask.h — CAN 接收遮罩(acceptance mask)計算器
 *
 * 給定「想收的 ID 範圍 [low, high]」，算出單一 Message Object 用的
 * 「比對 ID + mask」，並回報是否剛好涵蓋（還是有多收）。
 *
 * mask 位元語意（與 Bosch C_CAN / Nuvoton M480 一致）：
 *   bit = 1 → 該 ID 位元「要比對」（必須相等）
 *   bit = 0 → 該 ID 位元「不管」（don't care，0/1 都收）
 *
 * 算出的 u32Mask 是「ID 空間」的遮罩；要餵給 M480 的 CAN_SetRxMsgAndMsk()
 * 時，標準 ID 需 << 18 對齊暫存器，用 CAN_MaskToReg() 轉換。
 *****************************************************************************/
#ifndef CAN_MASK_H
#define CAN_MASK_H

#include <stdint.h>

typedef struct
{
    uint32_t u32FilterId;    /* 比對 ID（已對齊到 mask 邊界）         */
    uint32_t u32Mask;        /* ID 空間遮罩，bit=1 比對、bit=0 不管   */
    uint32_t u32CoverLow;    /* 此過濾器實際會收的最小 ID            */
    uint32_t u32CoverHigh;   /* 此過濾器實際會收的最大 ID            */
    uint8_t  u8Exact;        /* 1 = 剛好涵蓋 [low,high]；0 = 有多收   */
} CAN_MaskFilter_t;

/* 算出能涵蓋 [u32IdLow, u32IdHigh] 的單一 mask 過濾器。
 * u8IsExt：0 = 標準 11-bit、1 = 延伸 29-bit。low/high 順序顛倒會自動交換。*/
void CAN_MaskCalc(uint8_t u8IsExt, uint32_t u32IdLow, uint32_t u32IdHigh,
                  CAN_MaskFilter_t *pOut);

/* 模擬硬體過濾：此過濾器會不會收下 u32Id？回傳 1 = 收、0 = 丟。*/
int CAN_MaskAccepts(uint32_t u32FilterId, uint32_t u32Mask, uint32_t u32Id);

/* 把 ID 空間遮罩轉成 M480 暫存器要的值（標準 ID << 18、延伸 ID 不變）。
 * 等同 BSP 的 CAN_STD_ID_MASK() / CAN_EXT_ID_MASK()。*/
uint32_t CAN_MaskToReg(uint8_t u8IsExt, uint32_t u32Mask);

#endif /* CAN_MASK_H */
