/*
 * flexpwm_math.c - FlexPWM INIT/VALx arithmetic.
 *
 * Verifies: SQ-PWM-002 (host unit tests)
 * MPC5744PRM Rev. 6 chapter 40: counter runs INIT .. VAL1 inclusive.
 */
#include "sq_flexpwm_math.h"

uint16_t sq_pwm_period_counts(uint32_t motc_hz, uint32_t freq_hz)
{
    if (freq_hz == 0U) {
        return 0U;
    }
    return (uint16_t)(motc_hz / freq_hz);
}

sq_pwm_vals_t sq_pwm_edge_aligned(uint16_t period_counts,
                                  uint16_t duty_a_pct,
                                  uint16_t duty_b_pct)
{
    sq_pwm_vals_t v;
    uint16_t high_a;
    uint16_t high_b;

    v.init = 0U;
    v.val1 = (uint16_t)(period_counts - 1U);
    high_a = (uint16_t)((period_counts * (uint32_t)duty_a_pct) / 100U);
    high_b = (uint16_t)((period_counts * (uint32_t)duty_b_pct) / 100U);
    v.val2 = 0U;
    v.val3 = high_a;
    v.val4 = 0U;
    v.val5 = high_b;
    return v;
}
