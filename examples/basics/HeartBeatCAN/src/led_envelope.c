/*
 * @file led_envelope.c
 * @brief Fixed-point raised cosine and the potentiometer frequency map.
 *
 * The table is (1 - cos(phi)) / 2 at 256 points, scaled to the 8000-count
 * PWM period. No floating point is used on the target path.
 * Spec section 7.3. Verifies: HBC-T007, HBC-T008, HBC-T009.
 */
#include "led_breathing.h"
#include "tickless_time.h"

volatile uint32_t led_frequency_q16 = HBC_FREQ_Q16_ONE;

static const uint16_t led_breath_lut[256] = {
        0U,     3U,     8U,    15U,    24U,    36U,    51U,    68U,
       87U,   108U,   132U,   158U,   187U,   218U,   251U,   286U,
      324U,   363U,   405U,   449U,   496U,   544U,   595U,   647U,
      702U,   758U,   817U,   877U,   939U,  1003U,  1069U,  1137U,
     1206U,  1278U,  1350U,  1425U,  1501U,  1578U,  1657U,  1737U,
     1819U,  1902U,  1986U,  2071U,  2158U,  2246U,  2334U,  2424U,
     2515U,  2606U,  2699U,  2792U,  2886U,  2981U,  3076U,  3172U,
     3268U,  3365U,  3462U,  3559U,  3657U,  3755U,  3853U,  3951U,
     4049U,  4147U,  4245U,  4343U,  4441U,  4538U,  4635U,  4732U,
     4828U,  4924U,  5019U,  5114U,  5208U,  5301U,  5394U,  5485U,
     5576U,  5666U,  5754U,  5842U,  5929U,  6014U,  6098U,  6181U,
     6263U,  6343U,  6422U,  6499U,  6575U,  6650U,  6722U,  6794U,
     6863U,  6931U,  6997U,  7061U,  7123U,  7183U,  7242U,  7298U,
     7353U,  7405U,  7456U,  7504U,  7551U,  7595U,  7637U,  7676U,
     7714U,  7749U,  7782U,  7813U,  7842U,  7868U,  7892U,  7913U,
     7932U,  7949U,  7964U,  7976U,  7985U,  7992U,  7997U,  8000U,
     8000U,  7997U,  7992U,  7985U,  7976U,  7964U,  7949U,  7932U,
     7913U,  7892U,  7868U,  7842U,  7813U,  7782U,  7749U,  7714U,
     7676U,  7637U,  7595U,  7551U,  7504U,  7456U,  7405U,  7353U,
     7298U,  7242U,  7183U,  7123U,  7061U,  6997U,  6931U,  6863U,
     6794U,  6722U,  6650U,  6575U,  6499U,  6422U,  6343U,  6263U,
     6181U,  6098U,  6014U,  5929U,  5842U,  5754U,  5666U,  5576U,
     5485U,  5394U,  5301U,  5208U,  5114U,  5019U,  4924U,  4828U,
     4732U,  4635U,  4538U,  4441U,  4343U,  4245U,  4147U,  4049U,
     3951U,  3853U,  3755U,  3657U,  3559U,  3462U,  3365U,  3268U,
     3172U,  3076U,  2981U,  2886U,  2792U,  2699U,  2606U,  2515U,
     2424U,  2334U,  2246U,  2158U,  2071U,  1986U,  1902U,  1819U,
     1737U,  1657U,  1578U,  1501U,  1425U,  1350U,  1278U,  1206U,
     1137U,  1069U,  1003U,   939U,   877U,   817U,   758U,   702U,
      647U,   595U,   544U,   496U,   449U,   405U,   363U,   324U,
      286U,   251U,   218U,   187U,   158U,   132U,   108U,    87U,
       68U,    51U,    36U,    24U,    15U,     8U,     3U,     0U
};

uint32_t led_frequency_q16_from_adc(uint16_t raw, uint16_t adc_min,
                                    uint16_t adc_max, int *fault)
{
    uint32_t span;
    uint32_t position;
    uint32_t frequency;

    frequency = HBC_FREQ_Q16_ONE;
    *fault = 0;
    if (adc_max <= adc_min) {
        *fault = 1;
    } else if (raw <= adc_min) {
        frequency = HBC_FREQ_Q16_ONE;
    } else if (raw >= adc_max) {
        frequency = HBC_FREQ_Q16_ONE + (9UL * HBC_FREQ_Q16_ONE);
    } else {
        span = (uint32_t)adc_max - (uint32_t)adc_min;
        position = ((uint32_t)(raw - adc_min) * HBC_FREQ_Q16_ONE) / span;
        frequency = HBC_FREQ_Q16_ONE + (9UL * position);
    }
    return frequency;
}

uint16_t led_filter_sample(uint16_t *history, uint8_t *count, uint8_t *index,
                           uint16_t sample)
{
    uint32_t sum;
    uint8_t i;
    uint8_t used;
    uint16_t average;

    history[*index] = sample;
    *index = (uint8_t)((*index + 1U) & 3U);
    if (*count < 4U) {
        *count = (uint8_t)(*count + 1U);
    }
    sum = 0U;
    used = *count;
    for (i = 0U; i < used; i++) {
        sum += history[i];
    }
    average = (uint16_t)(sum / (uint32_t)used);
    return average;
}

void led_phase_advance(uint32_t *phase, uint32_t freq_q16,
                       uint32_t elapsed_counts)
{
    uint32_t hi;
    uint32_t lo;
    uint32_t shifted_hi;
    uint32_t add;

    /*
     * phase delta = freq_hz * elapsed / STM_HZ * 2^32
     *             = freq_q16 * elapsed * 2^16 / STM_HZ
     * The low 32 bits are the fraction of a cycle. Extra whole cycles
     * fall off the top of that word, which is what a phase accumulator
     * is supposed to do.
     */
    hbc_mul_u32(freq_q16, elapsed_counts, &hi, &lo);
    shifted_hi = (hi << 16) | (lo >> 16);
    lo <<= 16;
    add = hbc_div64_low(shifted_hi, lo, HBC_STM_HZ);
    *phase += add;
}

uint16_t led_duty_from_phase(uint32_t phase)
{
    return led_breath_lut[phase >> 24];
}
