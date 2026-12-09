/*
 * interrupt.c - PIT ISRs for GPIO modes B–E and contention workloads.
 * Implements: SQ-MODE-B, SQ-MODE-E, SQ-BENCH-008, SQ-BENCH-009
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "sq_bench.h"
#include "sq_gpio.h"
#include "sq_pit.h"
#include "sq_stm.h"

/* Provided by freertos_single.c / freertos_multi.c */
extern void sq_freertos_on_pit(void);
extern uint32_t sq_freertos_mode_active(void);

void sq_pit_gpio_isr(void)
{
    uint32_t t0;
    uint32_t t1;

    PIT_0.TIMER[SQ_PIT_GPIO_CHANNEL].TFLG.R = 1U;
    sq_isr_probe_high();
    t0 = sq_stm_now();
    sq_stats.irq_count = sq_stats.irq_count + 1U;

    if (sq_freertos_mode_active() != 0U) {
        sq_freertos_on_pit();
    } else if (sq_control.mode == SQ_MODE_E_PARALLEL) {
        sq_gpio_step_parallel();
        t1 = sq_stm_now();
        {
            uint32_t dt = t1 - t0;
            if (dt < sq_stats.exec_min) {
                sq_stats.exec_min = dt;
            }
            if (dt > sq_stats.exec_max) {
                sq_stats.exec_max = dt;
            }
        }
    } else {
        sq_gpio_step_changed();
        t1 = sq_stm_now();
        {
            uint32_t dt = t1 - t0;
            if (dt < sq_stats.exec_min) {
                sq_stats.exec_min = dt;
            }
            if (dt > sq_stats.exec_max) {
                sq_stats.exec_max = dt;
            }
        }
    }

    sq_isr_probe_low();
}

void sq_pit_contention_isr(void)
{
    volatile uint32_t spin;
    PIT_0.TIMER[SQ_PIT_CONTENTION_CH].TFLG.R = 1U;
    for (spin = 0U; spin < 50U; spin++) {
    }
}

void sq_mode_b_start(void)
{
    uint32_t irq_hz = sq_pit_stage_irq_hz(sq_control.stage);
    uint32_t ldval = 0U;
    uint32_t actual = 0U;

    (void)sq_pit_quantize(irq_hz, &ldval, &actual);
    sq_stats.requested_irq_hz = irq_hz;
    sq_stats.actual_irq_hz = actual;
    sq_stats.pit_ldval = ldval;
    sq_pit_gpio_start(ldval, 8U);
}

void sq_mode_e_start(void)
{
    sq_mode_b_start();
}
