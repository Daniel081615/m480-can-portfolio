/******************************************************************************
 * can_frame.h — 可攜的 CAN 訊框型別（不含任何 MCU 標頭）
 *
 * 這個結構刻意和 Nuvoton 的 STR_CANMSG_T 對齊概念，但去掉硬體相依，
 * 讓同一份「訊號編解碼」邏輯能在 PC 上單元測試，也能直接搬到 MCU。
 *****************************************************************************/
#ifndef CAN_FRAME_H
#define CAN_FRAME_H

#include <stdint.h>

/* 一筆傳統 CAN 訊框（payload 最多 8 byte） */
typedef struct
{
    uint32_t u32Id;        /* 訊息 ID（STD 0~0x7FF / EXT 0~0x1FFFFFFF）*/
    uint8_t  u8IdExt;      /* 0 = 標準 11-bit、1 = 延伸 29-bit          */
    uint8_t  u8Dlc;        /* Data Length Code，有效資料位元組數 0~8     */
    uint8_t  au8Data[8];   /* 資料，只有前 u8Dlc 個 byte 有意義          */
} CAN_Frame_t;

#endif /* CAN_FRAME_H */
