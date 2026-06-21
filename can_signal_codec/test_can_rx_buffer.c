/******************************************************************************
 * test_can_rx_buffer.c — state vs event 兩種收訊緩衝的單元測試
 *
 * 編譯並執行：
 *   gcc -Wall -Wextra -std=c11 can_rx_buffer.c test_can_rx_buffer.c -o test_can_rx_buffer
 *   ./test_can_rx_buffer
 *
 * 重點驗證「消費者太慢」時兩種策略的行為差異：
 *   - 狀態(Mailbox)：丟掉中間的舊值但永遠保有最新 → 對狀態訊號是對的。
 *   - 事件(Ring)   ：保序、滿了才丟並計 overrun → 對事件訊號是對的。
 *****************************************************************************/
#include <stdio.h>
#include "can_rx_buffer.h"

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

/* 快速造一筆帶指定 ID 的 frame（用 ID 當辨識記號） */
static CAN_Frame_t mk(uint32_t u32Id)
{
    CAN_Frame_t f = {0};
    f.u32Id = u32Id;
    f.u8Dlc = 1u;
    f.au8Data[0] = (uint8_t)u32Id;
    return f;
}

/* 狀態：連續 Put 三次都沒 Get → 只留最新，覆蓋計數正確 */
static void test_mailbox_keeps_latest(void)
{
    printf("test_mailbox_keeps_latest:\n");
    CAN_Mailbox_t box;
    CAN_MailboxInit(&box);

    CAN_Frame_t a = mk(0x10), b = mk(0x11), c = mk(0x12);
    CAN_MailboxPut(&box, &a);
    CAN_MailboxPut(&box, &b);   /* a 未讀就被蓋 */
    CAN_MailboxPut(&box, &c);   /* b 未讀就被蓋 */
    CHECK_EQ(box.u32Overwrites, 2u, "overwrites = 2");

    CAN_Frame_t out;
    CHECK_EQ(CAN_MailboxGet(&box, &out), 1u, "get returns new");
    CHECK_EQ(out.u32Id, 0x12u, "got latest (0x12)");
    CHECK_EQ(CAN_MailboxGet(&box, &out), 0u, "no new value after read");
}

/* 事件：保序 FIFO */
static void test_ring_fifo_order(void)
{
    printf("test_ring_fifo_order:\n");
    CAN_RingBuf_t rb;
    CAN_RingInit(&rb);

    CAN_Frame_t f1 = mk(1), f2 = mk(2), f3 = mk(3);
    CHECK_EQ(CAN_RingPush(&rb, &f1), 1u, "push 1");
    CHECK_EQ(CAN_RingPush(&rb, &f2), 1u, "push 2");
    CHECK_EQ(CAN_RingPush(&rb, &f3), 1u, "push 3");
    CHECK_EQ(CAN_RingCount(&rb), 3u, "count = 3");

    CAN_Frame_t out;
    CAN_RingPop(&rb, &out); CHECK_EQ(out.u32Id, 1u, "pop 1");
    CAN_RingPop(&rb, &out); CHECK_EQ(out.u32Id, 2u, "pop 2");
    CAN_RingPop(&rb, &out); CHECK_EQ(out.u32Id, 3u, "pop 3");
    CHECK_EQ(CAN_RingPop(&rb, &out), 0u, "pop empty returns 0");
}

/* 事件：塞爆 → overrun 計數，且既有資料(最舊的)保留 */
static void test_ring_overrun(void)
{
    printf("test_ring_overrun:\n");
    CAN_RingBuf_t rb;
    CAN_RingInit(&rb);

    /* 可用容量 = SIZE-1 = 7。推 7 筆成功，第 8、9 筆因滿被丟 */
    uint32_t i;
    for (i = 0; i < 7u; i++)
    {
        CAN_Frame_t f = mk(100u + i);
        CHECK_EQ(CAN_RingPush(&rb, &f), 1u, "push within capacity");
    }
    CAN_Frame_t over1 = mk(200), over2 = mk(201);
    CHECK_EQ(CAN_RingPush(&rb, &over1), 0u, "push when full -> 0");
    CHECK_EQ(CAN_RingPush(&rb, &over2), 0u, "push when full -> 0 again");
    CHECK_EQ(rb.u32Overrun, 2u, "overrun counted = 2");

    /* 最舊的 100 仍在（drop-newest，不動既有資料） */
    CAN_Frame_t out;
    CAN_RingPop(&rb, &out);
    CHECK_EQ(out.u32Id, 100u, "oldest (100) preserved");
}

/* 慢消費者情境：生產 20 筆，消費者每 5 筆才讀一次 */
static void test_slow_consumer(void)
{
    printf("test_slow_consumer:\n");
    CAN_Mailbox_t box;  CAN_MailboxInit(&box);
    CAN_RingBuf_t rb;   CAN_RingInit(&rb);

    uint32_t i, u32RingDelivered = 0u;
    CAN_Frame_t out;
    for (i = 1; i <= 20u; i++)
    {
        CAN_Frame_t f = mk(i);
        CAN_MailboxPut(&box, &f);        /* 狀態：一直覆蓋 */
        CAN_RingPush(&rb, &f);           /* 事件：排隊，滿了計 overrun */

        if ((i % 5u) == 0u)              /* 每 5 筆消費者才動一次 */
        {
            if (CAN_MailboxGet(&box, &out))
            {
                /* 狀態：每次拿到的都是「當下最新」(5,10,15,20) */
                CHECK_EQ(out.u32Id, i, "mailbox latest at checkpoint");
            }
            while (CAN_RingPop(&rb, &out)) { u32RingDelivered++; }  /* 事件：把累積的清光 */
        }
    }
    /* 事件：20 筆中，成功遞送的 + 因滿丟掉的 = 20（沒有「靜默消失」） */
    CHECK_EQ(u32RingDelivered + rb.u32Overrun, 20u, "ring: delivered + overrun = 20");
    printf("  -> ring delivered=%u, overrun=%u（事件每筆都有交代）\n",
           u32RingDelivered, rb.u32Overrun);
    printf("  -> mailbox overwrites=%u（狀態只在乎最新，覆蓋是預期）\n",
           box.u32Overwrites);
}

int main(void)
{
    printf("===== CAN rx-buffer (state vs event) unit tests =====\n");
    test_mailbox_keeps_latest();
    test_ring_fifo_order();
    test_ring_overrun();
    test_slow_consumer();
    printf("=====================================================\n");
    printf("PASS = %d, FAIL = %d\n", s_iPass, s_iFail);
    return (s_iFail == 0) ? 0 : 1;
}
