/*
 * heartbeat_tasks.c - the four CAN heartbeat producers.
 *
 * Implements: HB-CAN-002 .. HB-CAN-005, HB-CNT-001 .. HB-CNT-004,
 *             HB-RTOS-002, HB-RTOS-003, HB-RTOS-005, HB-MEM-002
 *
 * Each task, on every release: records its timing, builds its frame from
 * the counter's current value, puts it into the transmit queue without
 * waiting, advances the counter, and waits for its next release with
 * xTaskDelayUntil() on the grid that starts at tick 0. The counter
 * advances on every release, whether or not the frame got into the queue
 * or onto the bus (HB-CNT-004).
 */
#include "FreeRTOS.h"
#include "task.h"

#include "heartbeats.h"
#include "timing.h"

/* All periodic tasks count their releases from tick 0, the tick at which
 * the scheduler starts them. Implements: HB-RTOS-003 */
#define HB_EPOCH_TICK  ((TickType_t)0U)

/* Initial counter values: the one constant record a test may patch in a
 * copy of the image (const volatile: read from memory at start-up, never
 * folded into the code). Implements: HB-CNT-003 */
const volatile hb_initial_values_t heartbeat_initial_values = {
    0UL,     /* u32_inc */
    0U,      /* u16_inc */
    0U,      /* u8_inc */
    255U     /* u8_dec */
};

/* Static task memory. Implements: HB-MEM-002 */
static StaticTask_t hb_u32_tcb;
static StackType_t hb_u32_stack[HB_TASK_STACK_WORDS];
static TaskHandle_t hb_u32_handle;

static StaticTask_t hb_u16_tcb;
static StackType_t hb_u16_stack[HB_TASK_STACK_WORDS];
static TaskHandle_t hb_u16_handle;

static StaticTask_t hb_u8_inc_tcb;
static StackType_t hb_u8_inc_stack[HB_TASK_STACK_WORDS];
static TaskHandle_t hb_u8_inc_handle;

static StaticTask_t hb_u8_dec_tcb;
static StackType_t hb_u8_dec_stack[HB_TASK_STACK_WORDS];
static TaskHandle_t hb_u8_dec_handle;

/* One release: timing, then send the value the counter has now */
static void heartbeat_release(hb_task_t task, hb_msg_t msg, uint16_t id,
                              uint8_t dlc, uint32_t value, uint32_t period_ms,
                              BaseType_t delayed)
{
    hb_frame_t frame;
    uint32_t now = timing_now();

    hb_task_release(task, now, period_ms * TIMING_COUNTS_PER_MS,
                    (delayed != pdFALSE) ? 1 : 0);
    hb_frame_make(&frame, msg, id, dlc, value, now);
    can_tx_submit(&frame);
}

static void heartbeat_stack_mark(hb_task_t task)
{
    heartbeat_diag.task[task].stack_free_min =
        (uint32_t)uxTaskGetStackHighWaterMark(NULL);
}

/* Heartbeat_U32_Inc: 0x101, DLC 4, every 10 ms */
static void HeartbeatU32Task(void *arg)
{
    TickType_t last_wake = HB_EPOCH_TICK;
    BaseType_t delayed = pdTRUE;
    uint32_t counter = heartbeat_initial_values.u32_inc;

    (void)arg;
    for (;;) {
        heartbeat_release(HB_TASK_U32_INC, HB_MSG_U32_INC, HB_U32_INC_CAN_ID,
                          HB_U32_INC_DLC, counter, HB_U32_INC_PERIOD_MS, delayed);
        counter = hb_u32_next(counter);
        heartbeat_stack_mark(HB_TASK_U32_INC);
        delayed = xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(HB_U32_INC_PERIOD_MS));
    }
}

/* Heartbeat_U16_Inc: 0x102, DLC 2, every 100 ms */
static void HeartbeatU16Task(void *arg)
{
    TickType_t last_wake = HB_EPOCH_TICK;
    BaseType_t delayed = pdTRUE;
    uint16_t counter = heartbeat_initial_values.u16_inc;

    (void)arg;
    for (;;) {
        heartbeat_release(HB_TASK_U16_INC, HB_MSG_U16_INC, HB_U16_INC_CAN_ID,
                          HB_U16_INC_DLC, counter, HB_U16_INC_PERIOD_MS, delayed);
        counter = hb_u16_next(counter);
        heartbeat_stack_mark(HB_TASK_U16_INC);
        delayed = xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(HB_U16_INC_PERIOD_MS));
    }
}

/* Heartbeat_U8_Inc: 0x104, DLC 1, every 1000 ms */
static void HeartbeatU8IncTask(void *arg)
{
    TickType_t last_wake = HB_EPOCH_TICK;
    BaseType_t delayed = pdTRUE;
    uint8_t counter = heartbeat_initial_values.u8_inc;

    (void)arg;
    for (;;) {
        heartbeat_release(HB_TASK_U8_INC, HB_MSG_U8_INC, HB_U8_INC_CAN_ID,
                          HB_U8_INC_DLC, counter, HB_U8_INC_PERIOD_MS, delayed);
        counter = hb_u8_next(counter);
        heartbeat_stack_mark(HB_TASK_U8_INC);
        delayed = xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(HB_U8_INC_PERIOD_MS));
    }
}

/* Heartbeat_U8_Dec: 0x105, DLC 1, every 2000 ms */
static void HeartbeatU8DecTask(void *arg)
{
    TickType_t last_wake = HB_EPOCH_TICK;
    BaseType_t delayed = pdTRUE;
    uint8_t counter = heartbeat_initial_values.u8_dec;

    (void)arg;
    for (;;) {
        heartbeat_release(HB_TASK_U8_DEC, HB_MSG_U8_DEC, HB_U8_DEC_CAN_ID,
                          HB_U8_DEC_DLC, counter, HB_U8_DEC_PERIOD_MS, delayed);
        counter = hb_u8_prev(counter);
        heartbeat_stack_mark(HB_TASK_U8_DEC);
        delayed = xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(HB_U8_DEC_PERIOD_MS));
    }
}

void heartbeat_create_tasks(void)
{
    hb_u32_handle = xTaskCreateStatic(HeartbeatU32Task, "HB_U32",
                                      HB_TASK_STACK_WORDS, NULL,
                                      HB_U32_INC_PRIORITY, hb_u32_stack,
                                      &hb_u32_tcb);
    configASSERT(hb_u32_handle != NULL);

    hb_u16_handle = xTaskCreateStatic(HeartbeatU16Task, "HB_U16",
                                      HB_TASK_STACK_WORDS, NULL,
                                      HB_U16_INC_PRIORITY, hb_u16_stack,
                                      &hb_u16_tcb);
    configASSERT(hb_u16_handle != NULL);

    hb_u8_inc_handle = xTaskCreateStatic(HeartbeatU8IncTask, "HB_U8_INC",
                                         HB_TASK_STACK_WORDS, NULL,
                                         HB_U8_INC_PRIORITY, hb_u8_inc_stack,
                                         &hb_u8_inc_tcb);
    configASSERT(hb_u8_inc_handle != NULL);

    hb_u8_dec_handle = xTaskCreateStatic(HeartbeatU8DecTask, "HB_U8_DEC",
                                         HB_TASK_STACK_WORDS, NULL,
                                         HB_U8_DEC_PRIORITY, hb_u8_dec_stack,
                                         &hb_u8_dec_tcb);
    configASSERT(hb_u8_dec_handle != NULL);
}
