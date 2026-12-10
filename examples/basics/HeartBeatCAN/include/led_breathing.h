/*
 * @file led_breathing.h
 * @brief Raised-cosine brightness and the pot-to-frequency map.
 *
 * The envelope math has no hardware dependencies. Spec section 7.
 * Verifies: HBC-T007, HBC-T008, HBC-T009.
 */
#ifndef LED_BREATHING_H
#define LED_BREATHING_H

#include <stdint.h>

#include "heartbeat_config.h"

/**
 * @brief Latest breathing frequency in Hz, Q16 (1 Hz = 65536).
 *
 * The potentiometer task writes this word. The LED task reads it.
 * A 32-bit store is one aligned access on this core, so the reader
 * cannot observe a torn value. This is the one shared application
 * word; it is volatile so both tasks see the latest store.
 */
extern volatile uint32_t led_frequency_q16;

/**
 * @brief Map a raw ADC sample to a breathing frequency.
 * @param raw     ADC counts.
 * @param adc_min Calibrated count for 0 percent.
 * @param adc_max Calibrated count for 100 percent.
 * @param fault   Set to 1 when the calibration span is zero.
 * @return Frequency in Hz, Q16. A zero span returns 1 Hz.
 * @note f = 1 + 9P, with P saturated to [0, 1].
 */
uint32_t led_frequency_q16_from_adc(uint16_t raw, uint16_t adc_min,
                                    uint16_t adc_max, int *fault);

/**
 * @brief Push one sample through a 4-deep average.
 * @param history Four stored samples.
 * @param count   How many samples are valid, 0 to 4.
 * @param index   Next write position.
 * @param sample  New raw sample.
 * @return The average of the valid samples.
 */
uint16_t led_filter_sample(uint16_t *history, uint8_t *count, uint8_t *index,
                           uint16_t sample);

/**
 * @brief Advance the phase accumulator from elapsed STM counts.
 * @param phase          Full-cycle phase. 2^32 is one breath.
 * @param freq_q16       Breathing frequency in Hz, Q16.
 * @param elapsed_counts STM counts since the previous update.
 * @note The phase is not cleared when the frequency changes.
 */
void led_phase_advance(uint32_t *phase, uint32_t freq_q16,
                       uint32_t elapsed_counts);

/**
 * @brief Duty counts for the current phase, 0 to HBC_PWM_PERIOD.
 * @param phase Phase accumulator.
 * @return Raised-cosine duty. 0 is off, HBC_PWM_PERIOD is fully on
 *         before the driver clamps it inside the PWM period.
 */
uint16_t led_duty_from_phase(uint32_t phase);

/** @brief Create the LED task and the potentiometer task. */
void led_create_tasks(void);

#endif /* LED_BREATHING_H */
