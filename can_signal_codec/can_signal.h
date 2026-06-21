/******************************************************************************
 * can_signal.h — CAN 訊號（signal）編解碼 API（DBC 概念的最小實作）
 *
 * 一個「訊號」= 在 CAN frame 的資料區裡，從某個 start bit 起、占 bitLen 個
 * 位元的一個欄位。例如「車速」可能定義為「start bit 8、長度 16、scale 0.1」。
 *
 * 本檔分兩層，刻意分開讓可攜性最大：
 *   (1) Raw 層：純整數位元搬移，無浮點，MCU 可直接用。
 *   (2) Phys 層：raw <-> 工程值（scale/offset），用到 double，PC/需要時才用。
 *
 * 位元排列採 little-endian / Intel 格式（車用最常見）：
 *   bit 編號在 byte 內由 LSB(0) 到 MSB(7)，跨 byte 時往高 byte 連續延伸。
 *   start bit 指向訊號的「最低位元(LSB)」。
 *   （big-endian / Motorola 格式列為延伸 TODO。）
 *****************************************************************************/
#ifndef CAN_SIGNAL_H
#define CAN_SIGNAL_H

#include <stdint.h>

/* 一個訊號的定義（描述「資料區的哪幾個 bit 代表什麼」） */
typedef struct
{
    uint8_t u8StartBit;   /* 訊號 LSB 的位元位置，0~63                    */
    uint8_t u8BitLen;     /* 訊號長度（位元數），1~64                     */
    uint8_t u8Signed;     /* 1 = raw 視為二補數有號數；0 = 無號           */
    double  dScale;       /* 工程值 = raw * dScale + dOffset（0 視為 1）  */
    double  dOffset;
} CAN_Signal_t;

/*--------------------------------------------------------------------------*/
/* Raw 層：純整數，無浮點（MCU 友善）                                        */
/*--------------------------------------------------------------------------*/

/* 把 u64Raw 的低 bitLen 個位元寫進 pau8Data（只動到訊號占用的 bit，其餘不變） */
void CAN_SignalPackRaw(uint8_t *pau8Data, const CAN_Signal_t *pSig, uint64_t u64Raw);

/* 從 pau8Data 取出訊號的 raw 值；若 pSig->u8Signed 則回傳已做符號延伸的值 */
uint64_t CAN_SignalUnpackRaw(const uint8_t *pau8Data, const CAN_Signal_t *pSig);

/*--------------------------------------------------------------------------*/
/* Phys 層：raw <-> 工程值（用到 double）                                    */
/*--------------------------------------------------------------------------*/

/* raw -> 工程值（有號時會把 raw 當二補數解讀） */
double CAN_SignalRawToPhys(const CAN_Signal_t *pSig, uint64_t u64Raw);

/* 工程值 -> raw（四捨五入；回傳值可直接餵給 CAN_SignalPackRaw） */
uint64_t CAN_SignalPhysToRaw(const CAN_Signal_t *pSig, double dPhys);

#endif /* CAN_SIGNAL_H */
