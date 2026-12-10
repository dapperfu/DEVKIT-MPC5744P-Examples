/*
 * heart_math.c - the heartbeat pattern and the potentiometer's PWM
 * (host-testable).
 * Implements: SQ-LED-001, SQ-LED-004
 */
#include "sq_config.h"
#include "sq_heart_math.h"

uint32_t sq_heart_lit(uint32_t ms, uint32_t period_ms)
{
    uint32_t t;
    uint32_t second;

    if (period_ms == 0U) {
        return 0U;
    }
    t = ms % period_ms;
    second = period_ms / 4U;           /* the "dub", a quarter period on */
    if (t < SQ_HEART_PULSE_MS) {
        return 1U;                     /* the "lub" */
    }
    if ((t >= second) && (t < second + SQ_HEART_PULSE_MS)) {
        return 1U;
    }
    return 0U;
}

uint32_t sq_pot_duty(uint32_t raw)
{
    if (raw > SQ_POT_MAX) {
        raw = SQ_POT_MAX;
    }
    return ((raw * SQ_POT_PERIOD_MS) + (SQ_POT_MAX / 2U)) / SQ_POT_MAX;
}

uint32_t sq_pot_lit(uint32_t ms, uint32_t duty_ms)
{
    return ((ms % SQ_POT_PERIOD_MS) < duty_ms) ? 1U : 0U;
}
