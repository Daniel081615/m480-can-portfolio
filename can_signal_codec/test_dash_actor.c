/******************************************************************************
 * test_dash_actor.c — 儀表板 Actor 的單元測試（純 C、可在 PC 跑）
 *
 * 編譯並執行：
 *   gcc -Wall -Wextra -std=c11 can_signal.c can_rx_buffer.c dash_actor.c \
 *       test_dash_actor.c -o test_dash_actor -lm
 *   ./test_dash_actor
 *
 * 模擬「ISR 投訊息 → 主迴圈 Dash_Step 消化 → 驗證私有狀態」的完整流程，
 * 並驗證 actor 的關鍵性質：狀態私有、可複製多份、不認得的 ID 不會搞壞。
 *****************************************************************************/
#include <stdio.h>
#include "dash_actor.h"
#include "can_signal.h"

static int s_iPass = 0;
static int s_iFail = 0;

#define CHECK_EQ(actual, expect, name)                                       \
    do {                                                                     \
        unsigned long long a = (unsigned long long)(actual);                 \
        unsigned long long e = (unsigned long long)(expect);                 \
        if (a == e) { s_iPass++; printf("  [PASS] %s\n", (name)); }          \
        else { s_iFail++;                                                    \
            printf("  [FAIL] %s : got %llu, want %llu\n", (name), a, e); }   \
    } while (0)

#define CHECK_NEAR(actual, expect, name)                                     \
    do {                                                                     \
        double a = (double)(actual);                                         \
        double e = (double)(expect);                                         \
        double d = (a > e) ? (a - e) : (e - a);                              \
        if (d < 1e-6) { s_iPass++; printf("  [PASS] %s\n", (name)); }        \
        else { s_iFail++;                                                    \
            printf("  [FAIL] %s : got %.6f, want %.6f\n", (name), a, e); }   \
    } while (0)

/* --- 模擬發送端：把工程值編成 CAN frame（就是 ISR 之前 bus 上的內容） --- */
static CAN_Frame_t mkSpeed(double dKph)
{
    CAN_Frame_t f = {0};
    CAN_Signal_t s = { 0u, 16u, 0u, 0.01, 0.0 };
    f.u32Id = DASH_ID_SPEED; f.u8Dlc = 2u;
    CAN_SignalPackRaw(f.au8Data, &s, CAN_SignalPhysToRaw(&s, dKph));
    return f;
}
static CAN_Frame_t mkGear(uint8_t u8Gear)
{
    CAN_Frame_t f = {0};
    CAN_Signal_t s = { 0u, 4u, 0u, 1.0, 0.0 };
    f.u32Id = DASH_ID_GEAR; f.u8Dlc = 1u;
    CAN_SignalPackRaw(f.au8Data, &s, u8Gear);
    return f;
}
static CAN_Frame_t mkTemp(double dC)
{
    CAN_Frame_t f = {0};
    CAN_Signal_t s = { 0u, 8u, 0u, 1.0, -40.0 };
    f.u32Id = DASH_ID_TEMP; f.u8Dlc = 1u;
    CAN_SignalPackRaw(f.au8Data, &s, CAN_SignalPhysToRaw(&s, dC));
    return f;
}

/* 基本：投三種訊息 → Step → 私有狀態正確更新 */
static void test_basic_update(void)
{
    printf("test_basic_update:\n");
    DashActor_t dash;
    Dash_Init(&dash);

    CAN_Frame_t fa = mkSpeed(88.88), fb = mkGear(3), fc = mkTemp(-10.0);
    Dash_Post(&dash, &fa);
    Dash_Post(&dash, &fb);
    Dash_Post(&dash, &fc);
    Dash_Step(&dash, 0);                       /* 一次消化掉信箱裡三筆 */

    CHECK_NEAR(dash.dSpeedKph, 88.88, "speed updated");
    CHECK_EQ(dash.u8Gear, 3u, "gear updated");
    CHECK_NEAR(dash.dTempC, -10.0, "temp updated");
    CHECK_EQ(dash.u32Processed, 3u, "processed = 3");
}

/* 連續更新：狀態反映「最新」值 */
static void test_latest_wins(void)
{
    printf("test_latest_wins:\n");
    DashActor_t dash;
    Dash_Init(&dash);

    CAN_Frame_t s1 = mkSpeed(10.0), s2 = mkSpeed(60.0), s3 = mkSpeed(120.0);
    Dash_Post(&dash, &s1);
    Dash_Post(&dash, &s2);
    Dash_Post(&dash, &s3);
    Dash_Step(&dash, 0);

    CHECK_NEAR(dash.dSpeedKph, 120.0, "speed = latest (120)");
    CHECK_EQ(dash.u32Processed, 3u, "all 3 processed");
}

/* 不認得的 ID：計數,不影響狀態、不崩潰 */
static void test_unknown_id(void)
{
    printf("test_unknown_id:\n");
    DashActor_t dash;
    Dash_Init(&dash);

    CAN_Frame_t known = mkGear(5);
    CAN_Frame_t junk = {0};
    junk.u32Id = 0x7AB; junk.u8Dlc = 1u;       /* 這個 actor 不關心的 ID */

    Dash_Post(&dash, &known);
    Dash_Post(&dash, &junk);
    Dash_Step(&dash, 0);

    CHECK_EQ(dash.u8Gear, 5u, "known still applied");
    CHECK_EQ(dash.u32Unknown, 1u, "unknown counted = 1");
    CHECK_EQ(dash.u32Processed, 1u, "processed only the known one");
}

/* Actor 可複製多份,狀態互相隔離(因為沒有 file-scope global) */
static void test_two_instances_isolated(void)
{
    printf("test_two_instances_isolated:\n");
    DashActor_t front, rear;
    Dash_Init(&front);
    Dash_Init(&rear);

    CAN_Frame_t f1 = mkSpeed(30.0), f2 = mkSpeed(200.0);
    Dash_Post(&front, &f1);
    Dash_Post(&rear,  &f2);
    Dash_Step(&front, 0);
    Dash_Step(&rear,  0);

    CHECK_NEAR(front.dSpeedKph, 30.0,  "front instance state");
    CHECK_NEAR(rear.dSpeedKph, 200.0,  "rear instance state");
}

/* 完整情境:ISR 分批投遞,主迴圈分批 Step（時序不影響結果） */
static void test_isr_mainloop_flow(void)
{
    printf("test_isr_mainloop_flow:\n");
    DashActor_t dash;
    Dash_Init(&dash);

    /* 第一批(模擬 ISR) */
    CAN_Frame_t a = mkSpeed(50.0), b = mkGear(2);
    Dash_Post(&dash, &a);
    Dash_Post(&dash, &b);
    Dash_Step(&dash, 0);                       /* 主迴圈跑一圈 */
    CHECK_NEAR(dash.dSpeedKph, 50.0, "after batch1 speed");
    CHECK_EQ(dash.u8Gear, 2u, "after batch1 gear");

    /* 第二批 */
    CAN_Frame_t c = mkTemp(95.0), d = mkSpeed(55.5);
    Dash_Post(&dash, &c);
    Dash_Post(&dash, &d);
    Dash_Step(&dash, 0);
    CHECK_NEAR(dash.dTempC, 95.0, "after batch2 temp");
    CHECK_NEAR(dash.dSpeedKph, 55.5, "after batch2 speed");
    CHECK_EQ(dash.u32Processed, 4u, "total processed = 4");

    printf("  -> 儀表板狀態: 車速 %.2f km/h, 檔位 %u, 水溫 %.1f°C\n",
           dash.dSpeedKph, dash.u8Gear, dash.dTempC);
}

int main(void)
{
    printf("===== Dashboard actor unit tests =====\n");
    test_basic_update();
    test_latest_wins();
    test_unknown_id();
    test_two_instances_isolated();
    test_isr_mainloop_flow();
    printf("======================================\n");
    printf("PASS = %d, FAIL = %d\n", s_iPass, s_iFail);
    return (s_iFail == 0) ? 0 : 1;
}
