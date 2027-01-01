/* waveform.h - sine, square and sawtooth from one timebase; no hardware */
#ifndef WAVEFORM_H
#define WAVEFORM_H

#include <stdint.h>

/* Phase: 2^64 is one turn, so it wraps without an error that adds up */
typedef struct {
    uint64_t phase;
    uint64_t step;
    float step_hz;      /* frequency that step is for */
} wave_osc_t;

void wave_reset(wave_osc_t *o);
/* One sample period on; returns the phase before it, 0 <= p < 1 */
float wave_advance(wave_osc_t *o, float freq_hz, float sample_hz);
float wave_phase(float turns, float offset_deg);    /* 0 <= p < 1 */

float wave_sin(float turns);                        /* 0 <= turns < 1 */
float wave_square(float turns, float duty_pct);     /* +1, then -1 */
float wave_saw(float turns, int reverse);           /* -1 up to +1 */

/* clamp(50 + 40 y, 0, 100) */
float wave_to_duty(float y);

#endif
