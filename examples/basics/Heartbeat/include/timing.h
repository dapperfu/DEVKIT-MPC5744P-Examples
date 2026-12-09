/*
 * timing.h - a free-running 40 MHz time stamp counter on PIT_0 channel 1,
 * for measuring, never for timing.
 *
 * Implements: HB-TIM-001
 */
#ifndef TIMING_H
#define TIMING_H

#include <stdint.h>

#include "heartbeat_config.h"

/* Counts of the time stamp counter in one millisecond (25 ns each) */
#define TIMING_COUNTS_PER_MS  (PIT_CLOCK_HZ / 1000UL)

/* Start PIT_0 channel 1 counting down from 0xFFFFFFFF, without interrupt.
 * PIT_0 must be clocked (MC_ME PCTL30) and its MCR enabled by the caller. */
void timing_init(void);

/* The counter as an up-counting value: differences of two readings are
 * correct across the wrap (every 107 s) in unsigned arithmetic. */
uint32_t timing_now(void);

#endif /* TIMING_H */
