/* capture_math.h - eTimer captures to period and duty; no registers */
#ifndef CAPTURE_MATH_H
#define CAPTURE_MATH_H

#include <stdint.h>

/* Two periods and one pulse have to fit in the 16-bit counter */
#define CAPTURE_PERIOD_MAX 30000U

typedef struct {
    float freq_hz;
    float duty_pct;
    uint32_t high_ns;
    uint32_t low_ns;
} capture_t;

/* log2 of the prescaler (0 .. 7) that suits a frequency */
uint8_t capture_range(uint32_t clk_hz, float freq_hz);
/* rise, fall, next rise as the FIFOs give them. 0, or -1 when they cannot
 * be three edges in a row. */
int capture_eval(uint32_t clk_hz, uint8_t prsc, uint16_t rise, uint16_t fall,
                 uint16_t rise2, capture_t *out);

#endif
