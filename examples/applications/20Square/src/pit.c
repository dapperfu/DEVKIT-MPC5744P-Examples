/*
 * pit.c - PIT_0 channel 1 as the GPIO master interrupt.
 *
 * Implements: SQ-PIT-001, SQ-PIT-002
 * MPC5744PRM Rev. 6 chapter 44.
 *
 * LDVAL is programmed as (clock / hz) - 1. The actual rate is reported
 * whenever it differs from the request (never silently rounded).
 */
#include "MPC5744P.h"

#include "sq_config.h"
#include "sq_pit.h"
#include "sq_pit_math.h"

#define PIT_VECTOR_CH1  227U
#define PIT_VECTOR_CH2  228U
#define INTC_PSR_CPU0   0x8000U

int sq_pit_quantize(uint32_t requested_hz, uint32_t *ldval,
                    uint32_t *actual_hz)
{
    return sq_pit_quantize_hz(SQ_PIT_CLOCK_HZ, requested_hz, ldval, actual_hz);
}

uint32_t sq_pit_stage_irq_hz(uint32_t stage)
{
    return sq_pit_stage_irq_hz_math(SQ_STAGE0_IRQ_HZ, stage, SQ_STAGE_MAX);
}

void sq_pit_gpio_start(uint32_t ldval, uint8_t priority)
{
    PIT_0.MCR.R = 0x00000001UL;  /* MDIS=0, FRZ=1 */
    PIT_0.TIMER[SQ_PIT_GPIO_CHANNEL].TCTRL.R = 0U;
    PIT_0.TIMER[SQ_PIT_GPIO_CHANNEL].LDVAL.R = ldval;
    PIT_0.TIMER[SQ_PIT_GPIO_CHANNEL].TFLG.R = 1U;
    INTC_0.PSR[PIT_VECTOR_CH1].R = (uint16_t)(INTC_PSR_CPU0 | priority);
    PIT_0.TIMER[SQ_PIT_GPIO_CHANNEL].TCTRL.R = 0x3UL; /* TIE|TEN */
}

void sq_pit_gpio_stop(void)
{
    PIT_0.TIMER[SQ_PIT_GPIO_CHANNEL].TCTRL.R = 0U;
    PIT_0.TIMER[SQ_PIT_GPIO_CHANNEL].TFLG.R = 1U;
}

void sq_pit_contention_start(uint32_t ldval, uint8_t priority)
{
    PIT_0.TIMER[SQ_PIT_CONTENTION_CH].TCTRL.R = 0U;
    PIT_0.TIMER[SQ_PIT_CONTENTION_CH].LDVAL.R = ldval;
    PIT_0.TIMER[SQ_PIT_CONTENTION_CH].TFLG.R = 1U;
    INTC_0.PSR[PIT_VECTOR_CH2].R = (uint16_t)(INTC_PSR_CPU0 | priority);
    PIT_0.TIMER[SQ_PIT_CONTENTION_CH].TCTRL.R = 0x3UL;
}

void sq_pit_contention_stop(void)
{
    PIT_0.TIMER[SQ_PIT_CONTENTION_CH].TCTRL.R = 0U;
    PIT_0.TIMER[SQ_PIT_CONTENTION_CH].TFLG.R = 1U;
}
