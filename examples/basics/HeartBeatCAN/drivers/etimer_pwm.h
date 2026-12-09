/*
 * @file etimer_pwm.h
 * @brief 20 kHz PWM on eTimer_0 channel 5, which is the green LED.
 *
 * Spec section 7.3. Verifies: HBC-T008, HBC-T009.
 */
#ifndef ETIMER_PWM_H
#define ETIMER_PWM_H

#include <stdint.h>

/**
 * @brief Program eTimer_0 channel 5 and drive PC12 from it.
 * @note The carrier interrupt is left off. Red and blue are not touched.
 */
void etimer_pwm_init(void);

/**
 * @brief Set the on-time for the next carrier period.
 * @param duty Counts of the 8000-count period. 0 is off.
 * @note Active-low is the channel output polarity. A duty of one full
 *       period is clamped so the two compares are not equal.
 */
void etimer_pwm_set_duty(uint16_t duty);

#endif /* ETIMER_PWM_H */
