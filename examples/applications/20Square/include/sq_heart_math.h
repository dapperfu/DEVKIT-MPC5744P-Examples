/*
 * sq_heart_math.h - the heartbeat pattern of the on-board LEDs
 * (host-testable).
 *
 * The pattern is that of Linux's heartbeat LED trigger
 * (drivers/leds/trigger/ledtrig-heartbeat.c): a 70 ms pulse, a second
 * 70 ms pulse a quarter period after the first, then dark for the rest of
 * the period. For a period of 1000 ms: on 0-70 ms, off, on 250-320 ms,
 * off to 1000 ms.
 *
 * Implements: SQ-LED-001, SQ-LED-002
 */
#ifndef SQ_HEART_MATH_H
#define SQ_HEART_MATH_H

#include <stdint.h>

/* 1 when an LED beating with period_ms is lit ms milliseconds after the
 * start; 0 otherwise, and for a period of 0. */
uint32_t sq_heart_lit(uint32_t ms, uint32_t period_ms);

#endif /* SQ_HEART_MATH_H */
