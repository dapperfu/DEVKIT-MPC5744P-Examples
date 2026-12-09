/*
 * heartbeat_tasks.c - four periodic producers.
 *
 * They only keep their release times here. The counters and the queue are
 * added with the CAN producers.
 *
 * Implements: HB-RTOS-002, HB-RTOS-003
 */
#include "FreeRTOS.h"
#include "task.h"

#include "heartbeats.h"

static void producer_wait(uint32_t period_ms)
{
    TickType_t last_wake = 0U;

    for (;;) {
        (void)xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(period_ms));
    }
}

void HeartbeatU32Task(void *arg)
{
    (void)arg;
    producer_wait(HEARTBEAT_U32_PERIOD_MS);
}

void HeartbeatU16Task(void *arg)
{
    (void)arg;
    producer_wait(HEARTBEAT_U16_PERIOD_MS);
}

void HeartbeatU8IncTask(void *arg)
{
    (void)arg;
    producer_wait(HEARTBEAT_U8_INC_PERIOD_MS);
}

void HeartbeatU8DecTask(void *arg)
{
    (void)arg;
    producer_wait(HEARTBEAT_U8_DEC_PERIOD_MS);
}
