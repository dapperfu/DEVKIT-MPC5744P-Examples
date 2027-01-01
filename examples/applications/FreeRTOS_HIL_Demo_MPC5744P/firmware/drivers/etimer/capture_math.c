/* capture_math.c - eTimer captures to period and duty.
 * Implements: HIL-SRS-003 */
#include "capture_math.h"

uint8_t capture_range(uint32_t clk_hz, float freq_hz)
{
    float counts;
    uint8_t p = 0U;

    if (!(freq_hz > 0.0f)) {
        return 7U;
    }
    counts = (float)clk_hz / freq_hz;
    while ((counts > (float)CAPTURE_PERIOD_MAX) && (p < 7U)) {
        counts *= 0.5f;
        p++;
    }
    return p;
}

int capture_eval(uint32_t clk_hz, uint8_t prsc, uint16_t rise, uint16_t fall,
                 uint16_t rise2, capture_t *out)
{
    uint32_t period = (uint16_t)(rise2 - rise);     /* modulo 2^16 */
    uint32_t high = (uint16_t)(fall - rise);
    float ns = 1.0e9f * (float)(1UL << prsc) / (float)clk_hz;

    if ((period == 0U) || (high == 0U) || (high >= period)) {
        return -1;
    }
    out->freq_hz = (float)clk_hz / (float)(period << prsc);
    out->duty_pct = 100.0f * (float)high / (float)period;
    out->high_ns = (uint32_t)(((float)high * ns) + 0.5f);
    out->low_ns = (uint32_t)(((float)(period - high) * ns) + 0.5f);
    return 0;
}
