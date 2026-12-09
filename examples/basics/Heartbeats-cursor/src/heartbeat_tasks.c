/*
 * heartbeat_tasks.c - four periodic CAN producers.
 *
 * Each release sends the current counter, then steps it, whether or not the
 * queue accepted the frame. The period is xTaskDelayUntil from tick 0.
 *
 * Implements: HB-CAN-002, HB-CAN-003, HB-CAN-004, HB-CAN-005, HB-CNT-001,
 * HB-CNT-003, HB-CNT-004, HB-RTOS-003, HB-TX-002
 */
#include "FreeRTOS.h"
#include "task.h"

#include "heartbeats.h"

volatile heartbeat_counters_t heartbeat_counters __attribute__((section(".data"))) = {
    0U, 0U, 0U, 255U
};

volatile heartbeat_diag_t heartbeat_diag;

static void publish(uint16_t id, uint8_t dlc, const uint8_t *payload)
{
    heartbeat_frame_t frame;
    uint8_t i;

    frame.queued_stamp = heartbeat_pit_now();
    frame.id = id;
    frame.dlc = dlc;
    frame.pad = 0U;
    for (i = 0U; i < 4U; i++) {
        frame.data[i] = (i < dlc) ? payload[i] : 0U;
    }
    (void)heartbeat_queue_frame(&frame);
}

static void send_u32(void)
{
    uint8_t payload[4];
    uint32_t value = heartbeat_counters.u32;

    heartbeat_store_u32(payload, value);
    publish(HEARTBEAT_CAN_U32_ID, HEARTBEAT_U32_DLC, payload);
    heartbeat_counters.u32 = heartbeat_step_u32(value);
}

static void send_u16(void)
{
    uint8_t payload[4] = {0U, 0U, 0U, 0U};
    uint16_t value = heartbeat_counters.u16;

    heartbeat_store_u16(payload, value);
    publish(HEARTBEAT_CAN_U16_ID, HEARTBEAT_U16_DLC, payload);
    heartbeat_counters.u16 = heartbeat_step_u16(value);
}

static void send_u8_inc(void)
{
    uint8_t payload[4] = {0U, 0U, 0U, 0U};
    uint8_t value = heartbeat_counters.u8_inc;

    heartbeat_store_u8(payload, value);
    publish(HEARTBEAT_CAN_U8_INC_ID, HEARTBEAT_U8_DLC, payload);
    heartbeat_counters.u8_inc = heartbeat_step_u8_inc(value);
}

static void send_u8_dec(void)
{
    uint8_t payload[4] = {0U, 0U, 0U, 0U};
    uint8_t value = heartbeat_counters.u8_dec;

    heartbeat_store_u8(payload, value);
    publish(HEARTBEAT_CAN_U8_DEC_ID, HEARTBEAT_U8_DLC, payload);
    heartbeat_counters.u8_dec = heartbeat_step_u8_dec(value);
}

static void produce(heartbeat_task_id_t id, uint32_t period_ms, void (*send)(void))
{
    TickType_t last_wake = 0U;
    uint32_t pit_prev = 0U;
    int have_prev = 0;

    heartbeat_timebase_start();
    for (;;) {
        BaseType_t delayed = xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(period_ms));
        uint32_t pit_now = heartbeat_pit_now();
        int32_t phase = (int32_t)xTaskGetTickCount() - (int32_t)last_wake;

        heartbeat_note_release(id, (delayed != pdFALSE) ? 1 : 0, period_ms,
                               pit_now, pit_prev, have_prev, phase);
        pit_prev = pit_now;
        have_prev = 1;
        send();
    }
}

void HeartbeatU32Task(void *arg)
{
    (void)arg;
    produce(HB_TASK_U32, HEARTBEAT_U32_PERIOD_MS, send_u32);
}

void HeartbeatU16Task(void *arg)
{
    (void)arg;
    produce(HB_TASK_U16, HEARTBEAT_U16_PERIOD_MS, send_u16);
}

void HeartbeatU8IncTask(void *arg)
{
    (void)arg;
    produce(HB_TASK_U8_INC, HEARTBEAT_U8_INC_PERIOD_MS, send_u8_inc);
}

void HeartbeatU8DecTask(void *arg)
{
    (void)arg;
    produce(HB_TASK_U8_DEC, HEARTBEAT_U8_DEC_PERIOD_MS, send_u8_dec);
}
