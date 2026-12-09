/*
 * Host unit test of FlexPWM INIT/VALx arithmetic.
 * Verifies: SQ-PWM-002
 */
#include <stdio.h>
#include <stdlib.h>

#include "sq_flexpwm_math.h"

static int failures;

static void expect_u16(const char *name, uint16_t got, uint16_t want)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s: got %u want %u\n", name, got, want);
        failures++;
    }
}

int main(void)
{
    sq_pwm_vals_t v;

    expect_u16("4MHz counts", sq_pwm_period_counts(160000000UL, 4000000UL), 40U);
    expect_u16("125kHz counts", sq_pwm_period_counts(160000000UL, 125000UL), 1280U);

    v = sq_pwm_edge_aligned(40U, 50U, 25U);
    expect_u16("init", v.init, 0U);
    expect_u16("val1", v.val1, 39U);
    expect_u16("val2", v.val2, 0U);
    expect_u16("val3 50%", v.val3, 20U);
    expect_u16("val4", v.val4, 0U);
    expect_u16("val5 25%", v.val5, 10U);

    v = sq_pwm_edge_aligned(1280U, 50U, 50U);
    expect_u16("125k val1", v.val1, 1279U);
    expect_u16("125k val3", v.val3, 640U);
    expect_u16("125k val5", v.val5, 640U);

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    puts("test_flexpwm_math: ok");
    return 0;
}
