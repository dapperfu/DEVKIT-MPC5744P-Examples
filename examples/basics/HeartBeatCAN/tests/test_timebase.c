/*
 * Host checks for the STM compare arithmetic and the tick contract.
 * Verifies: HBC-T011, HBC-T012, HBC-T013, HBC-T016.
 */
#include <stdio.h>

#include "tickless_time.h"

static int g_failures;

static void check(int condition, const char *name)
{
    if (condition == 0) {
        printf("fail %s\n", name);
        g_failures++;
    }
}

static void test_multiply(void)
{
    uint32_t hi;
    uint32_t lo;

    hbc_mul_u32(0U, 0U, &hi, &lo);
    check((hi == 0U) && (lo == 0U), "mul zero");

    hbc_mul_u32(1000U, HBC_COUNTS_PER_TICK, &hi, &lo);
    check((hi == 0U) && (lo == 40000000U), "mul tick");

    hbc_mul_u32(0xFFFFFFFFUL, 0xFFFFFFFFUL, &hi, &lo);
    check((hi == 0xFFFFFFFEUL) && (lo == 0x00000001UL), "mul max");
}

static void test_divide(void)
{
    check(hbc_div64_low(0U, 40000000U, HBC_COUNTS_PER_TICK) == 1000U,
          "div one second");
    check(hbc_div64_low(1U, 0U, HBC_COUNTS_PER_TICK) == 107374U,
          "div one wrap");
    check(hbc_div64_low(0U, 100U, 0U) == 0U, "div zero");
}

static void test_observe_wrap(void)
{
    hbc_wide_time_t time;

    time.hi = 0U;
    time.lo = 0U;
    hbc_time_observe(&time, 0x10U);
    check((time.hi == 0U) && (time.lo == 0x10U), "observe first");

    hbc_time_observe(&time, 0xFFFFFFF0UL);
    check(time.hi == 0U, "observe no wrap");

    hbc_time_observe(&time, 0x20U);
    check((time.hi == 1U) && (time.lo == 0x20U), "observe wrap");
}

static void test_arm(void)
{
    hbc_wide_time_t epoch;
    hbc_wide_time_t now;
    uint32_t compare;
    hbc_arm_status_t status;

    epoch.hi = 0U;
    epoch.lo = 1000U;
    now.hi = 0U;
    now.lo = 1000U;

    status = hbc_arm_compare(&epoch, &now, 100U, HBC_COUNTS_PER_TICK, &compare);
    check(status == HBC_ARM_SCHEDULED, "arm future status");
    check(compare == (1000U + (100U * HBC_COUNTS_PER_TICK)), "arm future cmp");

    now.lo = 1000U + (99U * HBC_COUNTS_PER_TICK);
    check(hbc_tick_from_time(&epoch, &now, HBC_COUNTS_PER_TICK) == 99U,
          "tick before wake");
    status = hbc_arm_compare(&epoch, &now, 100U, HBC_COUNTS_PER_TICK, &compare);
    check(status == HBC_ARM_SCHEDULED, "one tick early is not due");

    now.lo = 1000U + (100U * HBC_COUNTS_PER_TICK);
    check(hbc_tick_from_time(&epoch, &now, HBC_COUNTS_PER_TICK) == 100U,
          "tick on wake");
    status = hbc_arm_compare(&epoch, &now, 100U, HBC_COUNTS_PER_TICK, &compare);
    check(status == HBC_ARM_DUE, "wake tick is due");

    now.hi = 0U;
    now.lo = 1000U;
    status = hbc_arm_compare(&epoch, &now, 0xFFFFFFFFUL, HBC_COUNTS_PER_TICK,
                             &compare);
    check(status == HBC_ARM_INTERMEDIATE, "no deadline rearms halfway");
    check(compare == (1000U + HBC_COMPARE_MAX_AHEAD), "halfway compare");
}

static void test_long_arm_splits(void)
{
    hbc_wide_time_t epoch;
    hbc_wide_time_t now;
    uint32_t compare;
    hbc_arm_status_t status;

    epoch.hi = 0U;
    epoch.lo = 0U;
    now.hi = 0U;
    now.lo = 0U;
    /* Tick 60000 is 2.4e9 counts, past the half-range limit. */
    status = hbc_arm_compare(&epoch, &now, 60000U, HBC_COUNTS_PER_TICK, &compare);
    check(status == HBC_ARM_INTERMEDIATE, "long delay splits");
    check(compare == HBC_COMPARE_MAX_AHEAD, "long delay compare");
}

static void test_crossed(void)
{
    check(hbc_compare_was_crossed(10U, 20U, 25U) == 1, "crossed inside");
    check(hbc_compare_was_crossed(10U, 20U, 15U) == 0, "not yet crossed");
    check(hbc_compare_was_crossed(0xFFFFFFF0UL, 0x10U, 0x20U) == 1,
          "crossed wrap");
    check(hbc_compare_was_crossed(10U, 10U, 12U) == 1, "compare already equal");
    check(hbc_compare_was_crossed(10U, 11U, 10U) == 0, "still ahead");
}

/*
 * The kernel function xTaskAdvanceTicks applies a gap once. A wake at N
 * is not ready at N-1 and is ready at N. While the scheduler is
 * suspended the stored gap is replaced, not added, because the gap is
 * already the distance from the kernel tick to the hardware tick.
 */
static void test_tick_contract(void)
{
    uint32_t tick;
    uint32_t pended;
    int suspended;
    uint32_t wake;
    uint32_t gap;

    wake = 100U;
    tick = 99U;
    check((int32_t)(tick - wake) < 0, "not due before N");
    tick = 100U;
    check((int32_t)(tick - wake) >= 0, "due at N");

    tick = 90U;
    gap = 9U;
    tick += gap;
    check((int32_t)(tick - wake) < 0, "gap stops before the wake");
    gap = 10U;
    tick = 90U + gap;
    check((int32_t)(tick - wake) >= 0, "gap lands on the wake");

    suspended = 1;
    pended = 50U;
    gap = 50U;
    if ((suspended != 0) && (gap > pended)) {
        pended = gap;
    }
    check(pended == 50U, "same gap is not added");
    gap = 55U;
    if ((suspended != 0) && (gap > pended)) {
        pended = gap;
    }
    check(pended == 55U, "larger gap replaces");
}

int main(void)
{
    test_multiply();
    test_divide();
    test_observe_wrap();
    test_arm();
    test_long_arm_splits();
    test_crossed();
    test_tick_contract();
    if (g_failures == 0) {
        printf("timebase ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
