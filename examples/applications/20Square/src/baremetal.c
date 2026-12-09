/*
 * baremetal.c - Mode A: STM busy-wait binary counter on the ten GPIOs.
 * The loop also polls the 1 kHz heartbeat timer (heart.c).
 * Implements: SQ-MODE-A, SQ-LED-003
 */
#include "sq_bench.h"
#include "sq_config.h"
#include "sq_gpio.h"
#include "sq_heart.h"
#include "sq_pit.h"
#include "sq_stm.h"

void sq_mode_a_run(void)
{
    uint32_t irq_hz = sq_pit_stage_irq_hz(sq_control.stage);
    uint32_t ticks_per_irq = SQ_STM_CLOCK_HZ / irq_hz;
    uint32_t next = sq_stm_now() + ticks_per_irq;
    uint32_t ldval = 0U;
    uint32_t actual = 0U;

    (void)sq_pit_quantize(irq_hz, &ldval, &actual);
    sq_stats.requested_irq_hz = irq_hz;
    sq_stats.actual_irq_hz = actual;
    sq_stats.pit_ldval = ldval;

    for (;;) {
        uint32_t now = sq_stm_now();

        sq_heart_poll();
        if ((int32_t)(now - next) >= 0) {
            sq_gpio_step_changed();
            next = next + ticks_per_irq;
            if ((int32_t)(sq_stm_now() - next) >= 0) {
                sq_stats.deadline_misses = sq_stats.deadline_misses + 1U;
                next = sq_stm_now() + ticks_per_irq;
            }
        }
    }
}
