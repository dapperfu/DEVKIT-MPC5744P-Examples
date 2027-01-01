/* pwm_math.h - FlexPWM prescaler, period and edges; no registers */
#ifndef PWM_MATH_H
#define PWM_MATH_H

#include <stdint.h>

/* The counter is signed and runs 0 .. period - 1. An edge at PWM_NEVER,
 * which no period reaches, does not happen. */
#define PWM_PERIOD_MAX  32000U
#define PWM_NEVER       0x7FFFU

typedef struct {
    uint16_t period;    /* counts */
    uint8_t  prsc;      /* log2 of the prescaler, 0 .. 7 */
} pwm_base_t;

typedef struct {
    uint16_t on;        /* count that sets the output */
    uint16_t off;       /* count that clears it */
} pwm_edge_t;

pwm_base_t pwm_base(uint32_t clk_hz, float freq_hz);
float pwm_base_hz(uint32_t clk_hz, pwm_base_t b);
pwm_edge_t pwm_edge(uint16_t period, float duty_pct, float phase_deg);
/* The duty cycle that the edges make */
float pwm_edge_duty(uint16_t period, pwm_edge_t e);

#endif
