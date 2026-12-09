/*
 * sq_stm.h - free-running STM_0 timebase for latency measurement.
 * Implements: SQ-TIM-001
 */
#ifndef SQ_STM_H
#define SQ_STM_H

#include <stdint.h>

void sq_stm_init(void);

/* Up-counting free-running counter at SQ_STM_CLOCK_HZ. */
uint32_t sq_stm_now(void);

#endif /* SQ_STM_H */
