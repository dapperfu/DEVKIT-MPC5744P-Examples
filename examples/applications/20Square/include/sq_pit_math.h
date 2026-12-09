/*
 * sq_pit_math.h - host-testable PIT rate quantisation.
 * Implements: SQ-PIT-002
 */
#ifndef SQ_PIT_MATH_H
#define SQ_PIT_MATH_H

#include <stdint.h>

int sq_pit_quantize_hz(uint32_t clock_hz, uint32_t requested_hz,
                       uint32_t *ldval, uint32_t *actual_hz);

uint32_t sq_pit_stage_irq_hz_math(uint32_t stage0_hz, uint32_t stage,
                                  uint32_t stage_max);

#endif /* SQ_PIT_MATH_H */
