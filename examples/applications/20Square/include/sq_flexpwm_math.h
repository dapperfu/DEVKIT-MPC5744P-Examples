/*
 * sq_flexpwm_math.h - host-testable FlexPWM INIT/VALx helpers.
 *
 * Inclusive counter range INIT..VAL1 has (VAL1 - INIT + 1) counts.
 * Implements: SQ-PWM-002
 */
#ifndef SQ_FLEXPWM_MATH_H
#define SQ_FLEXPWM_MATH_H

#include <stdint.h>

typedef struct {
    uint16_t init;
    uint16_t val1;
    uint16_t val2;  /* A rising */
    uint16_t val3;  /* A falling */
    uint16_t val4;  /* B rising */
    uint16_t val5;  /* B falling */
} sq_pwm_vals_t;

/* Edge-aligned independent A/B: A at duty_a_pct, B at duty_b_pct.
 * period_counts is the elapsed MOTC clocks per period (prescaler 1). */
sq_pwm_vals_t sq_pwm_edge_aligned(uint16_t period_counts,
                                  uint16_t duty_a_pct,
                                  uint16_t duty_b_pct);

/* Period counts for a target frequency at MOTC_CLK with PRSC=0. */
uint16_t sq_pwm_period_counts(uint32_t motc_hz, uint32_t freq_hz);

#endif /* SQ_FLEXPWM_MATH_H */
