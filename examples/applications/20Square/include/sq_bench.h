/*
 * sq_bench.h - GPIO modes, workloads, and the shared stats block.
 * Implements: SQ-MODE-001, SQ-BENCH-001, SQ-CTL-001
 */
#ifndef SQ_BENCH_H
#define SQ_BENCH_H

#include "sq_config.h"

extern volatile sq_control_t sq_control;
extern volatile sq_stats_t sq_stats;

void sq_control_init_defaults(void);

/* Advance the 10-bit GPIO counter and write changed bits (modes B/C shared). */
void sq_gpio_step_changed(void);

/* Mode E step: parallel writes. */
void sq_gpio_step_parallel(void);

void sq_mode_a_run(void);          /* bare-metal; does not return */
void sq_mode_b_start(void);        /* PIT ISR writes GPIO */
void sq_mode_c_start(void);        /* PIT notifies one FreeRTOS task */
void sq_mode_d_start(void);        /* PIT notifies ten FreeRTOS tasks */
void sq_mode_e_start(void);        /* PIT ISR parallel GPIO */

void sq_pit_gpio_isr(void);        /* vector 227 */
void sq_pit_contention_isr(void);  /* vector 228 */

/* Synthetic workloads. Measured utilisation is written to sq_stats. */
void sq_load_start(void);
void sq_load_stop(void);

#endif /* SQ_BENCH_H */
