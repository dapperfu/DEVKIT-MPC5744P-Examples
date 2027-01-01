/* pwm_math.c - FlexPWM prescaler, period and edges.
 * Implements: HIL-SRS-001, HIL-SRS-002 */
#include "pwm_math.h"

pwm_base_t pwm_base(uint32_t clk_hz, float freq_hz)
{
    pwm_base_t b = { 2U, 0U };
    float counts;

    if (!(freq_hz > 0.0f)) {        /* NaN too: as slow as it goes */
        b.period = PWM_PERIOD_MAX;
        b.prsc = 7U;
        return b;
    }
    counts = (float)clk_hz / freq_hz;
    while ((counts > (float)PWM_PERIOD_MAX) && (b.prsc < 7U)) {
        counts *= 0.5f;
        b.prsc++;
    }
    if (counts > (float)PWM_PERIOD_MAX) {
        counts = (float)PWM_PERIOD_MAX;
    }
    if (counts < 2.0f) {
        counts = 2.0f;
    }
    b.period = (uint16_t)(counts + 0.5f);
    return b;
}

float pwm_base_hz(uint32_t clk_hz, pwm_base_t b)
{
    return (float)clk_hz / (float)((uint32_t)b.period << b.prsc);
}

pwm_edge_t pwm_edge(uint16_t period, float duty_pct, float phase_deg)
{
    pwm_edge_t e = { PWM_NEVER, 0U };
    uint32_t high;
    uint32_t on;

    if (!(duty_pct > 0.0f)) {
        return e;
    }
    high = (duty_pct >= 100.0f) ? period
         : (uint32_t)(((float)period * duty_pct / 100.0f) + 0.5f);
    if (high == 0U) {
        return e;
    }
    if (high >= period) {
        e.on = 0U;
        e.off = PWM_NEVER;
        return e;
    }
    if (!(phase_deg > 0.0f) || (phase_deg >= 360.0f)) {
        phase_deg = 0.0f;
    }
    on = (uint32_t)((float)period * phase_deg / 360.0f) % period;
    e.on = (uint16_t)on;
    e.off = (uint16_t)((on + high) % period);
    return e;
}

float pwm_edge_duty(uint16_t period, pwm_edge_t e)
{
    if (e.on == PWM_NEVER) {
        return 0.0f;
    }
    if (e.off == PWM_NEVER) {
        return 100.0f;
    }
    return 100.0f * (float)(((uint32_t)e.off + period - e.on) % period) /
           (float)period;
}
