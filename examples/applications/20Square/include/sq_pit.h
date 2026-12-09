/*
 * sq_pit.h - PIT channel 1 GPIO timebase and optional contention IRQ.
 * Implements: SQ-PIT-001, SQ-PIT-002
 */
#ifndef SQ_PIT_H
#define SQ_PIT_H

#include <stdint.h>

typedef void (*sq_pit_isr_fn)(void);

/* Compute LDVAL and actual Hz for a requested IRQ rate on SQ_PIT_CLOCK_HZ.
 * Returns 0 on success. actual_hz and ldval are always written. */
int sq_pit_quantize(uint32_t requested_hz, uint32_t *ldval,
                    uint32_t *actual_hz);

/* Enable PIT module, program channel 1, install ISR via vector table,
 * set INTC priority. */
void sq_pit_gpio_start(uint32_t ldval, uint8_t priority);

void sq_pit_gpio_stop(void);

/* Contention channels for BENCH-008 / BENCH-009. */
void sq_pit_contention_start(uint32_t ldval, uint8_t priority);
void sq_pit_contention_stop(void);

/* Stage 0 IRQ rate << stage. */
uint32_t sq_pit_stage_irq_hz(uint32_t stage);

#endif /* SQ_PIT_H */
