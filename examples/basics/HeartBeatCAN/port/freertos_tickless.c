/*
 * @file freertos_tickless.c
 * @brief Arm STM_0 channel 0 from the absolute kernel deadline.
 *
 * Reference: MPC5744PRM
 * Revision: 6, 06/2016
 * Section: 42 System Timer Module, p. 1273; 7.9.1 STM clock, p. 225
 * Requirement: spec section 5.3, HBC-T011, HBC-T015
 * Rationale: The compare value is epoch + tick * counts. "Now plus a
 *            period" would accumulate drift. A compare left in the past
 *            waits a full wrap, so a crossed write is treated as due.
 * Verification: HBC-T011, HBC-T012, HBC-T015, HBC-T016
 *
 * FreeRTOS V11.2.0 is unqualified third-party software. This file is
 * the port delta described in docs/kernel-delta.md. It is not a
 * qualification and it is not an ISO 26262 compliance claim.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "MPC5744P.h"

#include "board_config.h"
#include "diagnostics.h"
#include "freertos_tickless.h"
#include "stm.h"
#include "tickless_time.h"

#define TICKLESS_PSR_CPU0     0x8000U
#define TICKLESS_SSCIR_SET    0x02U
#define TICKLESS_SSCIR_CLR    0x01U
#define TICKLESS_DUE_VECTOR   1
#define TICKLESS_GUARD        4

extern void hbc_wait(void);
extern const uint8_t hbc_wait_insn[];
extern void * volatile pxCurrentTCB;

extern BaseType_t xTaskAdvanceTicks(TickType_t ticks);

static hbc_wide_time_t tickless_epoch;
static hbc_wide_time_t tickless_now;
static volatile uint32_t tickless_next;
static volatile uint8_t tickless_started;
static volatile uint8_t tickless_servicing;

static void tickless_skip_wait(void)
{
    uint32_t *frame;

    frame = *(uint32_t * const *)pxCurrentTCB;
    if (frame[2] == (uint32_t)hbc_wait_insn) {
        frame[2] += 4U;
    }
}

/**
 * @brief Program the compare, or report that the deadline has passed.
 * @param tick_next Kernel tick to arm.
 * @return The arm status after the write-and-reread race check.
 */
static hbc_arm_status_t tickless_program(uint32_t tick_next)
{
    uint32_t before;
    uint32_t after;
    uint32_t compare;
    hbc_arm_status_t status;

    before = stm_now();
    hbc_time_observe(&tickless_now, before);
    status = hbc_arm_compare(&tickless_epoch, &tickless_now, tick_next,
                             HBC_COUNTS_PER_TICK, &compare);
    if (status == HBC_ARM_DUE) {
        stm_disarm_compare();
    } else {
        stm_arm_compare(compare);
        after = stm_now();
        hbc_time_observe(&tickless_now, after);
        if (hbc_compare_was_crossed(before, compare, after) != 0) {
            stm_disarm_compare();
            status = HBC_ARM_DUE;
        }
    }
    return status;
}

void freertos_tickless_start(void)
{
    uint32_t sample;

    sample = stm_now();
    tickless_epoch.hi = 0U;
    tickless_epoch.lo = sample;
    tickless_now.hi = 0U;
    tickless_now.lo = sample;
    tickless_next = 0xFFFFFFFFUL;
    tickless_servicing = 0U;
    tickless_started = 1U;

    INTC_0.SSCIR[TICKLESS_DUE_VECTOR].R = TICKLESS_SSCIR_CLR;
    INTC_0.PSR[TICKLESS_DUE_VECTOR].R =
        (uint16_t)(TICKLESS_PSR_CPU0 | BOARD_IRQ_STM);
    INTC_0.PSR[BOARD_STM_VECTOR].R =
        (uint16_t)(TICKLESS_PSR_CPU0 | BOARD_IRQ_STM);
}

void freertos_tickless_deadline_changed(uint32_t now, uint32_t next)
{
    (void)now;
    tickless_next = next;
    if ((tickless_started == 0U) || (tickless_servicing != 0U)) {
        return;
    }
    if (tickless_program(next) == HBC_ARM_DUE) {
        INTC_0.SSCIR[TICKLESS_DUE_VECTOR].R = TICKLESS_SSCIR_SET;
    }
}

void freertos_tickless_isr(void)
{
    BaseType_t yield;
    BaseType_t advanced;
    int32_t gap;
    uint32_t hardware_tick;
    uint32_t guard;
    hbc_arm_status_t status;

    tickless_servicing = 1U;
    yield = pdFALSE;
    tickless_skip_wait();
    stm_clear_flag();
    INTC_0.SSCIR[TICKLESS_DUE_VECTOR].R = TICKLESS_SSCIR_CLR;
    diag_timebase_isr();

    for (guard = 0U; guard < TICKLESS_GUARD; guard++) {
        hbc_time_observe(&tickless_now, stm_now());
        hardware_tick = hbc_tick_from_time(&tickless_epoch, &tickless_now,
                                           HBC_COUNTS_PER_TICK);
        gap = (int32_t)(hardware_tick - (uint32_t)xTaskGetTickCountFromISR());

        if (xTaskGetSchedulerState() == taskSCHEDULER_SUSPENDED) {
            if (gap > 0) {
                (void)xTaskAdvanceTicks((TickType_t)gap);
            }
            stm_disarm_compare();
            break;
        }

        advanced = pdFALSE;
        if (gap > 0) {
            advanced = xTaskAdvanceTicks((TickType_t)gap);
            if (advanced != pdFALSE) {
                yield = pdTRUE;
            }
        }

        status = tickless_program(tickless_next);
        if ((status != HBC_ARM_DUE) || (gap <= 0)) {
            /* A deadline still due at the current tick was either just
             * unblocked, or it cannot be applied yet. Do not pend this
             * interrupt again: that would spin. The next block rearms. */
            break;
        }
    }

    tickless_servicing = 0U;
    portYIELD_FROM_ISR(yield);
}

void freertos_tickless_suppress(unsigned long expected_idle_time)
{
    uint32_t stamp;

    (void)expected_idle_time;
    if (eTaskConfirmSleepModeStatus() == eAbortSleep) {
        return;
    }
    stamp = stm_now();
    diag_wait_enter(stamp);
    hbc_wait();
    diag_wait_exit(stm_now());
}
