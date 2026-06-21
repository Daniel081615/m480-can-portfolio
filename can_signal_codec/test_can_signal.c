/******************************************************************************
 * test_can_signal.c — CAN 訊號編解碼的單元測試（純 C、可在 PC 跑）
 *
 * 編譯並執行：
 *   gcc -Wall -Wextra -std=c11 can_signal.c test_can_signal.c -o test_can_signal
 *   ./test_can_signal
 *
 * 不依賴任何測試框架，用簡單的 CHECK 巨集累計通過 / 失敗數。
 *****************************************************************************/
#include <stdio.h>
#include <string.h>
#include "can_frame.h"
#include "can_signal.h"

static int s_iPass = 0;
static int s_iFail = 0;

/* 整數比較 */
#define CHECK_EQ(actual, expect, name)                                       \
    do {                                                                     \
        unsigned long long a = (unsigned long long)(actual);                 \
        unsigned long long e = (unsigned long long)(expect);                 \
        if (a == e) { s_iPass++; printf("  [PASS] %s\n", (name)); }          \
        else { s_iFail++;                                                    \
            printf("  [FAIL] %s : got 0x%llX, want 0x%llX\n", (name), a, e); }\
    } while (0)

/* 浮點近似比較（容差 1e-9） */
#define CHECK_NEAR(actual, expect, name)                                     \
    do {                                                                     \
        double a = (double)(actual);                                         \
        double e = (double)(expect);                                         \
        double d = (a > e) ? (a - e) : (e - a);                              \
        if (d < 1e-9) { s_iPass++; printf("  [PASS] %s\n", (name)); }        \
        else { s_iFail++;                                                    \
            printf("  [FAIL] %s : got %.9f, want %.9f\n", (name), a, e); }   \
    } while (0)

/* 測試 1：raw 來回一致（round-trip） */
static void test_roundtrip(void)
{
    printf("test_roundtrip:\n");
    CAN_Signal_t sig = { .u8StartBit = 0, .u8BitLen = 12, .u8Signed = 0,
                         .dScale = 1.0, .dOffset = 0.0 };
    uint8_t au8[8] = {0};
    CAN_SignalPackRaw(au8, &sig, 0x0ABCu & 0x0FFFu);
    CHECK_EQ(CAN_SignalUnpackRaw(au8, &sig), 0x0ABCu & 0x0FFFu, "12-bit round-trip");
}

/* 測試 2：已知位元樣式（little-endian 擺放正確） */
static void test_bit_layout(void)
{
    printf("test_bit_layout:\n");
    /* start=8、len=16、raw=0x1234 → 低位 byte 先放：data[1]=0x34, data[2]=0x12 */
    CAN_Signal_t sig = { .u8StartBit = 8, .u8BitLen = 16, .u8Signed = 0,
                         .dScale = 1.0, .dOffset = 0.0 };
    uint8_t au8[8] = {0};
    CAN_SignalPackRaw(au8, &sig, 0x1234u);
    CHECK_EQ(au8[1], 0x34u, "Intel layout data[1]");
    CHECK_EQ(au8[2], 0x12u, "Intel layout data[2]");
    CHECK_EQ(au8[0], 0x00u, "untouched byte stays 0");
}

/* 測試 3：跨 byte 邊界（start 不是 8 的倍數） */
static void test_cross_byte(void)
{
    printf("test_cross_byte:\n");
    CAN_Signal_t sig = { .u8StartBit = 4, .u8BitLen = 8, .u8Signed = 0,
                         .dScale = 1.0, .dOffset = 0.0 };
    uint8_t au8[8] = {0};
    CAN_SignalPackRaw(au8, &sig, 0xA5u);
    /* 0xA5 從 bit4 起：低 nibble 落在 data[0] 高位、高 nibble 落在 data[1] 低位 */
    CHECK_EQ(au8[0], 0x50u, "cross-byte low part");
    CHECK_EQ(au8[1], 0x0Au, "cross-byte high part");
    CHECK_EQ(CAN_SignalUnpackRaw(au8, &sig), 0xA5u, "cross-byte unpack back");
}

/* 測試 4：有號數的符號延伸 */
static void test_signed(void)
{
    printf("test_signed:\n");
    CAN_Signal_t sig = { .u8StartBit = 0, .u8BitLen = 8, .u8Signed = 1,
                         .dScale = 1.0, .dOffset = 0.0 };
    uint8_t au8[8] = {0};
    /* -1 的 8-bit 二補數是 0xFF；解出來符號延伸後應為 0xFFFF...FF（即 -1） */
    CAN_SignalPackRaw(au8, &sig, (uint64_t)(int64_t)-1);
    CHECK_EQ(au8[0], 0xFFu, "signed -1 packs to 0xFF");
    CHECK_EQ((int64_t)CAN_SignalUnpackRaw(au8, &sig), (int64_t)-1, "signed -1 unpack");
    CHECK_NEAR(CAN_SignalRawToPhys(&sig, CAN_SignalUnpackRaw(au8, &sig)), -1.0, "signed -1 phys");
}

/* 測試 5：工程值縮放（典型：溫度 raw, scale 0.1, offset -40） */
static void test_phys_scaling(void)
{
    printf("test_phys_scaling:\n");
    CAN_Signal_t sig = { .u8StartBit = 16, .u8BitLen = 16, .u8Signed = 0,
                         .dScale = 0.1, .dOffset = -40.0 };
    uint8_t au8[8] = {0};
    /* 想表示 25.0 度：raw = (25-(-40))/0.1 = 650 = 0x028A */
    uint64_t u64Raw = CAN_SignalPhysToRaw(&sig, 25.0);
    CHECK_EQ(u64Raw, 650u, "phys 25.0 -> raw 650");
    CAN_SignalPackRaw(au8, &sig, u64Raw);
    CHECK_NEAR(CAN_SignalRawToPhys(&sig, CAN_SignalUnpackRaw(au8, &sig)), 25.0, "raw -> phys 25.0");
}

/* 測試 6：一個 frame 裝多個訊號，模擬真實 ECU 訊息 */
static void test_multi_signal_frame(void)
{
    printf("test_multi_signal_frame:\n");
    CAN_Frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.u32Id   = 0x100;
    frame.u8IdExt = 0;
    frame.u8Dlc   = 8;

    /* 車速：bit0 起 16 bits，scale 0.01 km/h */
    CAN_Signal_t sigSpeed = { 0, 16, 0, 0.01, 0.0 };
    /* 檔位：bit16 起 4 bits，無縮放 */
    CAN_Signal_t sigGear  = { 16, 4, 0, 1.0, 0.0 };
    /* 溫度：bit24 起 8 bits，有號，offset -40 */
    CAN_Signal_t sigTemp  = { 24, 8, 1, 1.0, -40.0 };

    CAN_SignalPackRaw(frame.au8Data, &sigSpeed, CAN_SignalPhysToRaw(&sigSpeed, 88.88));
    CAN_SignalPackRaw(frame.au8Data, &sigGear,  CAN_SignalPhysToRaw(&sigGear,  3));
    CAN_SignalPackRaw(frame.au8Data, &sigTemp,  CAN_SignalPhysToRaw(&sigTemp,  -10.0));

    CHECK_NEAR(CAN_SignalRawToPhys(&sigSpeed, CAN_SignalUnpackRaw(frame.au8Data, &sigSpeed)), 88.88, "speed");
    CHECK_NEAR(CAN_SignalRawToPhys(&sigGear,  CAN_SignalUnpackRaw(frame.au8Data, &sigGear)),  3.0,   "gear");
    CHECK_NEAR(CAN_SignalRawToPhys(&sigTemp,  CAN_SignalUnpackRaw(frame.au8Data, &sigTemp)),  -10.0, "temp");

    printf("  frame data = %02X %02X %02X %02X %02X %02X %02X %02X\n",
           frame.au8Data[0], frame.au8Data[1], frame.au8Data[2], frame.au8Data[3],
           frame.au8Data[4], frame.au8Data[5], frame.au8Data[6], frame.au8Data[7]);
}

int main(void)
{
    printf("===== CAN signal codec unit tests =====\n");
    test_roundtrip();
    test_bit_layout();
    test_cross_byte();
    test_signed();
    test_phys_scaling();
    test_multi_signal_frame();
    printf("=======================================\n");
    printf("PASS = %d, FAIL = %d\n", s_iPass, s_iFail);
    return (s_iFail == 0) ? 0 : 1;
}
