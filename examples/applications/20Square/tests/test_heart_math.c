/*
 * Host unit test of the heartbeat pattern.
 * Verifies: SQ-LED-001, SQ-LED-002
 */
#include <stdio.h>

#include "sq_config.h"
#include "sq_heart_math.h"

static int failures;

static void expect_u32(const char *name, uint32_t ms, uint32_t got,
                       uint32_t want)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s at %u ms: got %u want %u\n", name, ms, got,
                want);
        failures++;
    }
}

/* Count the lit milliseconds and the rising edges of one period */
static void check_period(const char *name, uint32_t period_ms,
                         uint32_t want_lit, uint32_t want_rises)
{
    uint32_t ms;
    uint32_t lit = 0U;
    uint32_t rises = 0U;
    uint32_t prev = sq_heart_lit(period_ms - 1U, period_ms);

    for (ms = 0U; ms < period_ms; ms++) {
        uint32_t now = sq_heart_lit(ms, period_ms);

        lit += now;
        if ((now != 0U) && (prev == 0U)) {
            rises++;
        }
        prev = now;
    }
    expect_u32(name, period_ms, lit, want_lit);
    expect_u32(name, period_ms, rises, want_rises);
}

int main(void)
{
    static const struct {
        uint32_t ms;
        uint32_t lit;
    } red[] = {
        { 0U, 1U }, { 69U, 1U }, { 70U, 0U }, { 249U, 0U }, { 250U, 1U },
        { 319U, 1U }, { 320U, 0U }, { 999U, 0U }, { 1000U, 1U },
        { 1250U, 1U }, { 1320U, 0U }
    };
    static const struct {
        uint32_t ms;
        uint32_t lit;
    } blue[] = {
        { 0U, 1U }, { 69U, 1U }, { 70U, 0U }, { 124U, 0U }, { 125U, 1U },
        { 194U, 1U }, { 195U, 0U }, { 499U, 0U }, { 500U, 1U }, { 625U, 1U }
    };
    unsigned i;

    for (i = 0U; i < sizeof red / sizeof red[0]; i++) {
        expect_u32("red 1 Hz", red[i].ms,
                   sq_heart_lit(red[i].ms, SQ_HEART_RED_PERIOD_MS), red[i].lit);
    }
    for (i = 0U; i < sizeof blue / sizeof blue[0]; i++) {
        expect_u32("blue 2 Hz", blue[i].ms,
                   sq_heart_lit(blue[i].ms, SQ_HEART_BLUE_PERIOD_MS),
                   blue[i].lit);
    }
    /* Two 70 ms pulses per beat */
    check_period("red period", SQ_HEART_RED_PERIOD_MS, 140U, 2U);
    check_period("blue period", SQ_HEART_BLUE_PERIOD_MS, 140U, 2U);
    expect_u32("period 0", 0U, sq_heart_lit(5U, 0U), 0U);

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    puts("test_heart_math: ok");
    return 0;
}
