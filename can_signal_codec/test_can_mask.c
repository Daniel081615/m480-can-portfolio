/******************************************************************************
 * test_can_mask.c — CAN 接收遮罩計算器的單元測試（純 C、可在 PC 跑）
 *
 * 編譯並執行：
 *   gcc -Wall -Wextra -std=c11 can_mask.c test_can_mask.c -o test_can_mask
 *   ./test_can_mask
 *****************************************************************************/
#include <stdio.h>
#include "can_mask.h"

static int s_iPass = 0;
static int s_iFail = 0;

#define CHECK_EQ(actual, expect, name)                                       \
    do {                                                                     \
        unsigned long long a = (unsigned long long)(actual);                 \
        unsigned long long e = (unsigned long long)(expect);                 \
        if (a == e) { s_iPass++; printf("  [PASS] %s\n", (name)); }          \
        else { s_iFail++;                                                    \
            printf("  [FAIL] %s : got 0x%llX, want 0x%llX\n", (name), a, e); }\
    } while (0)

/* 測試 1：單一 ID → 精準比對（mask 全 1） */
static void test_single_id(void)
{
    printf("test_single_id:\n");
    CAN_MaskFilter_t f;
    CAN_MaskCalc(0, 0x200, 0x200, &f);
    CHECK_EQ(f.u32Mask, 0x7FFu, "single mask = 0x7FF");
    CHECK_EQ(f.u32FilterId, 0x200u, "single filter = 0x200");
    CHECK_EQ(f.u8Exact, 1u, "single exact");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x200), 1u, "accepts 0x200");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x201), 0u, "rejects 0x201");
}

/* 測試 2：對齊的 0x200~0x20F → mask 0x7F0，剛好涵蓋 */
static void test_aligned_block(void)
{
    printf("test_aligned_block:\n");
    CAN_MaskFilter_t f;
    CAN_MaskCalc(0, 0x200, 0x20F, &f);
    CHECK_EQ(f.u32Mask, 0x7F0u, "block mask = 0x7F0");
    CHECK_EQ(f.u32FilterId, 0x200u, "block filter = 0x200");
    CHECK_EQ(f.u32CoverLow, 0x200u, "cover low");
    CHECK_EQ(f.u32CoverHigh, 0x20Fu, "cover high");
    CHECK_EQ(f.u8Exact, 1u, "block exact");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x200), 1u, "accepts 0x200");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x208), 1u, "accepts 0x208");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x20F), 1u, "accepts 0x20F");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x210), 0u, "rejects 0x210");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x1FF), 0u, "rejects 0x1FF");
    /* 暫存器值：標準 ID 要 << 18 */
    CHECK_EQ(CAN_MaskToReg(0, f.u32Mask), (0x7F0u << 18), "reg mask (std <<18)");
}

/* 測試 3：非對齊範圍 0x200~0x205 → 會多收，u8Exact=0 */
static void test_overcover(void)
{
    printf("test_overcover:\n");
    CAN_MaskFilter_t f;
    CAN_MaskCalc(0, 0x200, 0x205, &f);
    CHECK_EQ(f.u32Mask, 0x7F8u, "overcover mask = 0x7F8");
    CHECK_EQ(f.u32CoverHigh, 0x207u, "covers up to 0x207");
    CHECK_EQ(f.u8Exact, 0u, "not exact (leaks 0x206/0x207)");
    /* 想要的範圍內都收 */
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x205), 1u, "accepts wanted 0x205");
    /* 多收的：硬體會收，需軟體再濾 */
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x206), 1u, "leaks 0x206 (needs SW filter)");
}

/* 測試 4：延伸 29-bit，低 8 位放行 */
static void test_extended(void)
{
    printf("test_extended:\n");
    CAN_MaskFilter_t f;
    CAN_MaskCalc(1, 0x18FF0000, 0x18FF00FF, &f);
    CHECK_EQ(f.u32Mask, 0x1FFFFF00u, "ext mask = 0x1FFFFF00");
    CHECK_EQ(f.u8Exact, 1u, "ext exact");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x18FF0000), 1u, "accepts low end");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x18FF00FF), 1u, "accepts high end");
    CHECK_EQ(CAN_MaskAccepts(f.u32FilterId, f.u32Mask, 0x18FF0100), 0u, "rejects 0x18FF0100");
    /* 延伸 ID 暫存器值不位移 */
    CHECK_EQ(CAN_MaskToReg(1, f.u32Mask), 0x1FFFFF00u, "reg mask (ext no shift)");
}

/* 測試 5：low/high 顛倒輸入也要正確 */
static void test_swapped_input(void)
{
    printf("test_swapped_input:\n");
    CAN_MaskFilter_t f;
    CAN_MaskCalc(0, 0x20F, 0x200, &f);   /* 故意反過來 */
    CHECK_EQ(f.u32Mask, 0x7F0u, "swapped still 0x7F0");
    CHECK_EQ(f.u32FilterId, 0x200u, "swapped filter 0x200");
}

/* 示範：印出一個過濾器的人類可讀說明 */
static void demo(void)
{
    printf("demo (收 0x200~0x20F):\n");
    CAN_MaskFilter_t f;
    CAN_MaskCalc(0, 0x200, 0x20F, &f);
    printf("  CAN_SetRxMsgAndMsk(CAN0, MSG(5), CAN_STD_ID, 0x%03X, CAN_STD_ID_MASK(0x%03X));\n",
           f.u32FilterId, f.u32Mask);
    printf("  實際涵蓋 0x%03X ~ 0x%03X，%s\n",
           f.u32CoverLow, f.u32CoverHigh, f.u8Exact ? "剛好" : "有多收(需軟體細篩)");
}

int main(void)
{
    printf("===== CAN mask calculator unit tests =====\n");
    test_single_id();
    test_aligned_block();
    test_overcover();
    test_extended();
    test_swapped_input();
    demo();
    printf("==========================================\n");
    printf("PASS = %d, FAIL = %d\n", s_iPass, s_iFail);
    return (s_iFail == 0) ? 0 : 1;
}
