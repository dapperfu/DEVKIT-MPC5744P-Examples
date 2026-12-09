/*
 * test_counters.c - host unit test of the counters' modulo arithmetic and
 * of the send-then-advance order, over every value of the 8 and 16 bit
 * counters and the 32 bit boundary.
 *
 * Verifies: HB-CNT-001, HB-CNT-002, HB-CNT-003
 */
#include <stdint.h>

#include "heartbeats.h"
#include "hbtest.h"

/* The host build has no image, so it has its own initial values, with the
 * values the requirement gives. The image's are in heartbeat_tasks.c. */
const volatile hb_initial_values_t heartbeat_initial_values = { 0UL, 0U, 0U, 255U };

static void test_u8_inc(void)
{
    uint8_t v = 0U;
    unsigned i;

    for (i = 0U; i < 255U; i++) {
        CHECK_EQ(hb_u8_next(v), v + 1U);
        v = hb_u8_next(v);
    }
    CHECK_EQ(v, 255U);
    CHECK_EQ(hb_u8_next(255U), 0U);                /* 255 -> 0 */
}

static void test_u8_dec(void)
{
    uint8_t v = 255U;
    unsigned i;

    for (i = 0U; i < 255U; i++) {
        CHECK_EQ(hb_u8_prev(v), v - 1U);
        v = hb_u8_prev(v);
    }
    CHECK_EQ(v, 0U);
    CHECK_EQ(hb_u8_prev(0U), 255U);                /* 0 -> 255 */
}

static void test_u16_inc(void)
{
    uint16_t v = 0U;
    unsigned long i;

    for (i = 0UL; i < 65535UL; i++) {
        if (hb_u16_next(v) != (uint16_t)(v + 1U)) {
            CHECK(0);
        }
        v = hb_u16_next(v);
    }
    CHECK_EQ(v, 65535U);
    CHECK_EQ(hb_u16_next(65535U), 0U);             /* 65535 -> 0 */
}

static void test_u32_inc(void)
{
    CHECK_EQ(hb_u32_next(0UL), 1UL);
    CHECK_EQ(hb_u32_next(0x7FFFFFFFUL), 0x80000000UL);
    CHECK_EQ(hb_u32_next(0xFFFFFFFEUL), 0xFFFFFFFFUL);
    CHECK_EQ(hb_u32_next(0xFFFFFFFFUL), 0UL);      /* 4294967295 -> 0 */
}

/* A full cycle of each narrow counter comes back to where it started:
 * 256 releases of the U8 counters, 65536 of the U16 counter. */
static void test_full_cycles(void)
{
    uint8_t inc = 17U;
    uint8_t dec = 17U;
    uint16_t w = 4242U;
    unsigned long i;

    for (i = 0UL; i < 256UL; i++) {
        inc = hb_u8_next(inc);
        dec = hb_u8_prev(dec);
    }
    CHECK_EQ(inc, 17U);
    CHECK_EQ(dec, 17U);
    for (i = 0UL; i < 65536UL; i++) {
        w = hb_u16_next(w);
    }
    CHECK_EQ(w, 4242U);
}

/* The producer sends the current value, then advances: the first frame
 * carries the initial value (HB-CNT-001, HB-CNT-003). */
static void test_send_then_advance(void)
{
    hb_frame_t f;
    uint8_t dec = heartbeat_initial_values.u8_dec;
    uint32_t u32 = heartbeat_initial_values.u32_inc;

    hb_frame_make(&f, HB_MSG_U8_DEC, HB_U8_DEC_CAN_ID, HB_U8_DEC_DLC, dec, 0U);
    dec = hb_u8_prev(dec);
    CHECK_EQ(f.data[0], 255U);
    CHECK_EQ(dec, 254U);

    hb_frame_make(&f, HB_MSG_U32_INC, HB_U32_INC_CAN_ID, HB_U32_INC_DLC, u32, 0U);
    u32 = hb_u32_next(u32);
    CHECK_EQ(hb_get_be(f.data, 4U), 0UL);
    CHECK_EQ(u32, 1UL);
}

/* The rollover intervals of the requirements follow from the periods */
static void test_rollover_intervals(void)
{
    CHECK_EQ(256UL * HB_U8_INC_PERIOD_MS, 256000UL);          /* 256 s */
    CHECK_EQ(256UL * HB_U8_DEC_PERIOD_MS, 512000UL);          /* 512 s */
    CHECK_EQ(65536UL * HB_U16_INC_PERIOD_MS, 6553600UL);      /* 109.23 min */
}

int main(void)
{
    test_u8_inc();
    test_u8_dec();
    test_u16_inc();
    test_u32_inc();
    test_full_cycles();
    test_send_then_advance();
    test_rollover_intervals();
    return hbtest_report("test_counters");
}
