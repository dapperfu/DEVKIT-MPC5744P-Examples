/*
 * sq_heart_math.h - the smoke test of the on-board LEDs (host-testable):
 * the heartbeat pattern of red, and blue's brightness from the
 * potentiometer.
 *
 * The pattern is that of Linux's heartbeat LED trigger
 * (drivers/leds/trigger/ledtrig-heartbeat.c): a 70 ms pulse, a second
 * 70 ms pulse a quarter period after the first, then dark for the rest of
 * the period. For a period of 1000 ms: on 0-70 ms, off, on 250-320 ms,
 * off to 1000 ms.
 *
 * Blue is lit for sq_pot_duty() ms of every SQ_POT_PERIOD_MS ms: 0 at one
 * end of the potentiometer, always at the other.
 *
 * Implements: SQ-LED-001, SQ-LED-004
 */
#ifndef SQ_HEART_MATH_H
#define SQ_HEART_MATH_H

#include <stdint.h>

/* 1 when an LED beating with period_ms is lit ms milliseconds after the
 * start; 0 otherwise, and for a period of 0. */
uint32_t sq_heart_lit(uint32_t ms, uint32_t period_ms);

/* Lit ms of each SQ_POT_PERIOD_MS for an ADC result raw (0..SQ_POT_MAX,
 * larger clamped), rounded to the nearest ms */
uint32_t sq_pot_duty(uint32_t raw);

/* 1 when blue is lit ms milliseconds after the start, at duty_ms */
uint32_t sq_pot_lit(uint32_t ms, uint32_t duty_ms);

#endif /* SQ_HEART_MATH_H */
