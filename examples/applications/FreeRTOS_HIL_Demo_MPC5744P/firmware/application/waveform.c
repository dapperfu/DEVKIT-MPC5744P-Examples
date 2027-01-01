/* waveform.c - sine, square and sawtooth from one timebase.
 * Implements: HIL-SRS-008 */
#include "waveform.h"

#define TURN_F 18446744073709551616.0f      /* 2^64, exact */

void wave_reset(wave_osc_t *o)
{
    o->phase = 0U;
    o->step = 0U;
    o->step_hz = 0.0f;
}

float wave_advance(wave_osc_t *o, float freq_hz, float sample_hz)
{
    uint32_t top = (uint32_t)(o->phase >> 40);      /* 24 bits: exact */

    if (freq_hz != o->step_hz) {
        o->step_hz = freq_hz;
        o->step = ((freq_hz > 0.0f) && (freq_hz < sample_hz))
                ? (uint64_t)((freq_hz / sample_hz) * TURN_F) : 0U;
    }
    o->phase += o->step;
    return (float)top * (1.0f / 16777216.0f);
}

float wave_phase(float turns, float offset_deg)
{
    float p = turns + (offset_deg / 360.0f);

    if (!((p > -1000.0f) && (p < 1000.0f))) {
        return 0.0f;
    }
    p -= (float)(int32_t)p;
    if (p < 0.0f) {
        p += 1.0f;
    }
    return (p < 1.0f) ? p : 0.0f;
}

float wave_sin(float turns)
{
    float x = turns * 4.0f;         /* quarter turns */
    float s = 1.0f;
    float x2;

    if (x >= 2.0f) {
        x -= 2.0f;
        s = -1.0f;
    }
    if (x > 1.0f) {
        x = 2.0f - x;
    }
    /* Taylor series of sin(pi/2 x) to x^11: below 1e-6 for 0 <= x <= 1 */
    x2 = x * x;
    return s * x * (1.5707963268f + x2 * (-0.6459640975f +
           x2 * (0.0796926262f + x2 * (-0.0046817541f +
           x2 * (0.0001604412f - (x2 * 0.0000035988f))))));
}

float wave_square(float turns, float duty_pct)
{
    return ((turns * 100.0f) < duty_pct) ? 1.0f : -1.0f;
}

float wave_saw(float turns, int reverse)
{
    float y = (2.0f * turns) - 1.0f;

    return (reverse != 0) ? -y : y;
}

float wave_to_duty(float y)
{
    float d = 50.0f + (40.0f * y);

    if (!(d > 0.0f)) {
        return 0.0f;
    }
    return (d > 100.0f) ? 100.0f : d;
}
