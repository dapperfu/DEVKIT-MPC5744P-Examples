/*
 * @file freertos_tickless.h
 * @brief STM compare tick for the forked FreeRTOS scheduler.
 *
 * Spec section 5. Verifies: HBC-T011, HBC-T015, HBC-T016.
 */
#ifndef FREERTOS_TICKLESS_H
#define FREERTOS_TICKLESS_H

#include <stdint.h>

/**
 * @brief Capture the STM epoch and enable the compare interrupt.
 * @note Called from xPortStartScheduler. Does not arm a compare and
 *       does not start PIT_0.
 */
void freertos_tickless_start(void);

/**
 * @brief Idle path. Confirms sleep, then executes wait.
 * @param expected_idle_time Ticks the kernel expects to sleep. Unused:
 *        the compare is already armed for the next deadline.
 * @note Does not step the tick. The compare interrupt did.
 */
void freertos_tickless_suppress(unsigned long expected_idle_time);

/**
 * @brief STM channel 0 interrupt, and the software interrupt used when
 *        a deadline is already due.
 * @note Steps over the wait instruction when the idle task was stopped
 *       on it, then advances the kernel tick to the hardware tick.
 */
void freertos_tickless_isr(void);

/**
 * @brief Re-arm the compare after the next wake time changes.
 * @param now  Current kernel tick.
 * @param next Next xNextTaskUnblockTime. portMAX_DELAY means no task is waiting.
 * @note Does not call xTaskAdvanceTicks and does not enable interrupts.
 *       A deadline that is already due pends a software interrupt instead.
 */
void freertos_tickless_deadline_changed(uint32_t now, uint32_t next);

#endif /* FREERTOS_TICKLESS_H */
