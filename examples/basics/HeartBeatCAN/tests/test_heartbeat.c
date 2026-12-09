/*
 * Host checks for the four counters.
 * Verifies: HBC-T001, HBC-T002, HBC-T003, HBC-T004, HBC-T005, HBC-T006,
 * HBC-T013.
 */
#include <stdio.h>

#include "heartbeat.h"

static int g_failures;

static void check(int condition, const char *name)
{
    if (condition == 0) {
        printf("fail %s\n", name);
        g_failures++;
    }
}

static void test_first_release(void)
{
    hbc_counter_t slots[HBC_SLOT_COUNT];
    hbc_frame_t frames[HBC_SLOT_COUNT];
    uint32_t count;

    hbc_counters_init(slots);
    count = hbc_counters_service(slots, HBC_SLOT_COUNT, 0U, frames,
                                 HBC_SLOT_COUNT);
    check(count == 4U, "four frames at the origin");
    check(frames[0].can_id == HBC_ID_U8_INC, "id order 100");
    check(frames[1].can_id == HBC_ID_U8_DEC, "id order 101");
    check(frames[2].can_id == HBC_ID_U16_INC, "id order 102");
    check(frames[3].can_id == HBC_ID_U16_DEC, "id order 103");
    check((frames[0].data[0] == 0U) && (frames[0].dlc == 1U), "u8 inc init");
    check(frames[1].data[0] == 255U, "u8 dec init");
    check((frames[2].data[0] == 0U) && (frames[2].data[1] == 0U), "u16 inc init");
    check((frames[3].data[0] == 0xFFU) && (frames[3].data[1] == 0xFFU),
          "u16 dec init little endian");
    check(hbc_next_deadline(slots, HBC_SLOT_COUNT) == HBC_PERIOD_U16_DEC_MS,
          "next deadline is 50 ms");
}

static void test_steps_and_rollover(void)
{
    hbc_counter_t slots[HBC_SLOT_COUNT];
    hbc_frame_t frame;
    uint32_t i;
    uint16_t expected;

    hbc_counters_init(slots);
    check(hbc_counter_service(&slots[0], 0U, &frame) == 1, "u8 first");
    expected = 1U;
    for (i = 1U; i <= 256U; i++) {
        check(hbc_counter_service(&slots[0], i * HBC_PERIOD_U8_INC_MS,
                                  &frame) == 1, "u8 service");
        check(frame.data[0] == (uint8_t)expected, "u8 step");
        expected = (uint16_t)((expected + 1U) & 0xFFU);
    }
    check(frame.data[0] == 0U, "u8 rolled to 0");

    hbc_counters_init(slots);
    check(hbc_counter_service(&slots[1], 0U, &frame) == 1, "u8 dec first");
    check(hbc_counter_service(&slots[1], HBC_PERIOD_U8_DEC_MS, &frame) == 1,
          "u8 dec second");
    check(frame.data[0] == 254U, "u8 dec step");

    hbc_counters_init(slots);
    slots[3].value = 0U;
    slots[3].deadline = HBC_PERIOD_U16_DEC_MS;
    check(hbc_counter_service(&slots[3], HBC_PERIOD_U16_DEC_MS, &frame) == 1,
          "u16 dec sends the zero it is holding");
    check(frame.data[0] == 0U, "u16 dec held zero");
    check(hbc_counter_service(&slots[3], 2U * HBC_PERIOD_U16_DEC_MS, &frame) == 1,
          "u16 dec next period");
    check((frame.data[0] == 0xFFU) && (frame.data[1] == 0xFFU),
          "u16 dec rollover");
}

static void test_no_burst(void)
{
    hbc_counter_t slots[HBC_SLOT_COUNT];
    hbc_frame_t frames[HBC_SLOT_COUNT];
    uint32_t count;

    hbc_counters_init(slots);
    (void)hbc_counter_service(&slots[2], 0U, &frames[0]);
    /* Due at 100 ms, observed at 200 ms. One frame, not two. */
    count = hbc_counters_service(&slots[2], 1U, 200U, frames, 1U);
    check(count == 1U, "one frame when a period was missed");
    check(frames[0].missed == 1U, "missed the 100 ms point");
    check(frames[0].data[0] == 2U, "counter jumped the missed value");
    check(slots[2].value == 3U, "stored counter is the next value");
    check(slots[2].overruns == 1U, "overrun recorded");
    check(slots[2].deadline == 300U, "grid did not move");
}

static void test_not_before(void)
{
    hbc_counter_t slots[HBC_SLOT_COUNT];
    hbc_frame_t frame;

    hbc_counters_init(slots);
    (void)hbc_counter_service(&slots[3], 0U, &frame);
    check(hbc_counter_service(&slots[3], HBC_PERIOD_U16_DEC_MS - 1U,
                              &frame) == 0, "not before the deadline");
    check(hbc_counter_service(&slots[3], HBC_PERIOD_U16_DEC_MS, &frame) == 1,
          "on the deadline");
}

int main(void)
{
    test_first_release();
    test_steps_and_rollover();
    test_no_burst();
    test_not_before();
    if (g_failures == 0) {
        printf("heartbeat ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
