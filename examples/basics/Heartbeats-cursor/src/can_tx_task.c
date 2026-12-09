/*
 * can_tx_task.c - event-driven transmit task.
 *
 * Blocks until a later commit gives it the static queue.
 *
 * Implements: HB-RTOS-002
 */
#include "FreeRTOS.h"
#include "task.h"

#include "heartbeats.h"

void CanTxTask(void *arg)
{
    (void)arg;

    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}
