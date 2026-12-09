/*
 * Host unit test of PIT rate quantisation.
 * Verifies: SQ-PIT-002
 */
#include <stdio.h>

#include "sq_pit_math.h"

static int failures;

static void expect_i(const char *name, int got, int want)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s: got %d want %d\n", name, got, want);
        failures++;
    }
}

static void expect_u32(const char *name, uint32_t got, uint32_t want)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s: got %u want %u\n", name, got, want);
        failures++;
    }
}

int main(void)
{
    uint32_t ldval = 0U;
    uint32_t actual = 0U;
    int rc;

    rc = sq_pit_quantize_hz(40000000UL, 1000U, &ldval, &actual);
    expect_i("1000 exact rc", rc, 0);
    expect_u32("1000 ldval", ldval, 39999U);
    expect_u32("1000 actual", actual, 1000U);

    expect_u32("stage0", sq_pit_stage_irq_hz_math(1024U, 0U, 11U), 1024U);
    expect_u32("stage3", sq_pit_stage_irq_hz_math(1024U, 3U, 11U), 8192U);
    expect_u32("stage11", sq_pit_stage_irq_hz_math(1024U, 11U, 11U), 2097152U);

    /* 2_097_152 Hz on a 40 MHz PIT is not exact: must report error. */
    rc = sq_pit_quantize_hz(40000000UL, 2097152U, &ldval, &actual);
    expect_i("stage11 reports error", rc, 1);
    expect_u32("stage11 ldval", ldval, 18U); /* counts=19 */
    expect_u32("stage11 actual", actual, 40000000UL / 19UL);

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    puts("test_pit_quantize: ok");
    return 0;
}
