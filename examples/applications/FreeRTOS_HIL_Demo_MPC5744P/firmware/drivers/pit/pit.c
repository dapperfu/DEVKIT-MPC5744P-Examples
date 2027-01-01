/* pit.c - STM_0 as free-running counter, PIT_0 channels, INTC priorities.
 * Implements: HIL-SRS-018 */
#include "MPC5744P.h"
#include "pit.h"

pit_stat_t pit_stat;
static uint32_t last;

void time_init(void)
{
    STM_0.CR.R = 0U;
    STM_0.CNT.R = 0U;
    STM_0.CR.R = 3U;                 /* TEN, FRZ, divide by 1 */
    PIT_0.MCR.R = 1U;                /* module on, FRZ */
}

uint32_t stm_now(void)
{
    return STM_0.CNT.R;
}

void irq_enable(uint32_t vector, uint32_t priority)
{
    INTC_0.PSR[vector].R = (uint16_t)(0x8000U | priority);
}

void pit_next(uint32_t ch, uint32_t counts)
{
    PIT_0.TIMER[ch].LDVAL.R = counts - 1U;
}

void pit_start(uint32_t ch, uint32_t counts)
{
    PIT_0.TIMER[ch].TCTRL.R = 0U;
    pit_next(ch, counts);
    PIT_0.TIMER[ch].TFLG.R = 1U;
    PIT_0.TIMER[ch].TCTRL.R = 3U;    /* TIE, TEN */
}

void pit_stop(uint32_t ch)
{
    PIT_0.TIMER[ch].TCTRL.R = 0U;
    PIT_0.TIMER[ch].TFLG.R = 1U;
}

void pit_ack(uint32_t ch)
{
    PIT_0.TIMER[ch].TFLG.R = 1U;
}

void pit_test_start(uint32_t period_us)
{
    pit_stop(PIT_CH_TEST);
    pit_stat.count = 0U;
    pit_stat.min = 0xFFFFFFFFUL;
    pit_stat.max = 0U;
    if (period_us != 0U) {
        irq_enable(226U + PIT_CH_TEST, 5U);
        pit_start(PIT_CH_TEST, period_us * STM_PER_US);
    }
}

void pit_test_isr(void)
{
    uint32_t now = stm_now();
    uint32_t dt = now - last;

    pit_ack(PIT_CH_TEST);
    last = now;
    if (pit_stat.count != 0U) {      /* the first has nothing before it */
        if (dt < pit_stat.min) {
            pit_stat.min = dt;
        }
        if (dt > pit_stat.max) {
            pit_stat.max = dt;
        }
    }
    pit_stat.count++;
}
