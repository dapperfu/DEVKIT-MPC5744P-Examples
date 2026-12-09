/*
 * can_tx_task.c - CanTxTask, the only writer of the FlexCAN_0 transmit
 * mailboxes, and the static queue the producers fill.
 *
 * Implements: HB-TX-001, HB-TX-002, HB-TX-003, HB-TX-004, HB-TX-005,
 *             HB-TIM-003, HB-MEM-002, HB-MEM-003
 *
 *   producers --(queue, never waits)--> CanTxTask --> mailbox 0..3
 *        mailbox sent --(IFLAG, vector 522)--> semaphore of free mailboxes
 *
 * CanTxTask blocks on the queue while there is nothing to send, and on the
 * semaphore while every mailbox is busy. When no mailbox frees within
 * CAN_TX_MAILBOX_TIMEOUT_MS (no ACK: no other node, no 12 V for the SBC
 * transceiver, bus off) it takes the pending mailboxes back and goes on, so
 * the queue drains and the producers never block.
 */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include "flexcan0.h"
#include "heartbeats.h"
#include "timing.h"

/* Static storage of the queue, the semaphore and the task */
static StaticQueue_t can_tx_queue_buf;
static uint8_t can_tx_queue_storage[CAN_TX_QUEUE_LENGTH * sizeof(hb_frame_t)];
static QueueHandle_t can_tx_queue;

static StaticSemaphore_t mailbox_sem_buf;
static SemaphoreHandle_t mailbox_sem;

static StaticTask_t can_tx_tcb;
static StackType_t can_tx_stack[CAN_TX_STACK_WORDS];
static TaskHandle_t can_tx_handle;

/* Which mailboxes hold a frame, and of which message. Changed by
 * CanTxTask (inside critical sections) and by the transmit interrupt. */
static volatile uint32_t mailbox_busy;
static uint8_t mailbox_msg[CAN_TX_MAILBOX_COUNT];

void can_tx_submit(const hb_frame_t *frame)
{
    volatile hb_msg_stats_t *s = &heartbeat_diag.msg[frame->msg];
    UBaseType_t waiting;

    /* Timeout 0: a producer never waits for room. Implements: HB-TX-002 */
    if (xQueueSend(can_tx_queue, frame, 0U) != pdPASS) {
        s->overflow = s->overflow + 1U;
        return;
    }
    s->queued = s->queued + 1U;

    taskENTER_CRITICAL();
    waiting = CAN_TX_QUEUE_LENGTH - uxQueueSpacesAvailable(can_tx_queue);
    if (waiting > heartbeat_diag.queue_high_water) {
        heartbeat_diag.queue_high_water = waiting;
    }
    taskEXIT_CRITICAL();
}

/* Transmit-complete interrupt (vector 522, src/flexcan0.c) */
void can_tx_complete_from_isr(uint8_t mb, BaseType_t *higher_priority_woken)
{
    uint32_t bit = 1UL << mb;

    /* A mailbox taken back by abort_pending() may still finish a frame
     * that was on the bus: it is no longer ours, so it gives nothing. */
    if ((mailbox_busy & bit) != 0UL) {
        mailbox_busy = mailbox_busy & ~bit;
        heartbeat_diag.msg[mailbox_msg[mb]].sent =
            heartbeat_diag.msg[mailbox_msg[mb]].sent + 1U;
        (void)xSemaphoreGiveFromISR(mailbox_sem, higher_priority_woken);
        flexcan0_rearm_errors();
    }
}

/* No mailbox freed in time: take back every one still waiting.
 * Implements: HB-TX-004 */
static void abort_pending(void)
{
    uint8_t mb;

    heartbeat_diag.tx_timeouts = heartbeat_diag.tx_timeouts + 1U;
    for (mb = 0U; mb < CAN_TX_MAILBOX_COUNT; mb++) {
        uint32_t bit = 1UL << mb;

        if ((mailbox_busy & bit) == 0UL) {
            continue;
        }
        if (flexcan0_inactivate(mb) == 0) {
            continue;                       /* sent meanwhile: the interrupt frees it */
        }
        taskENTER_CRITICAL();
        if ((mailbox_busy & bit) != 0UL) {
            mailbox_busy = mailbox_busy & ~bit;
            heartbeat_diag.msg[mailbox_msg[mb]].aborted =
                heartbeat_diag.msg[mailbox_msg[mb]].aborted + 1U;
            (void)xSemaphoreGive(mailbox_sem);
        }
        taskEXIT_CRITICAL();
    }
}

static uint8_t claim_mailbox(uint8_t msg)
{
    uint8_t mb;

    taskENTER_CRITICAL();
    for (mb = 0U; mb < CAN_TX_MAILBOX_COUNT; mb++) {
        if ((mailbox_busy & (1UL << mb)) == 0UL) {
            break;
        }
    }
    /* The semaphore counts the free mailboxes, so one is free here */
    configASSERT(mb < CAN_TX_MAILBOX_COUNT);
    mailbox_busy = mailbox_busy | (1UL << mb);
    mailbox_msg[mb] = msg;
    taskEXIT_CRITICAL();

    return mb;
}

static void record_submit_latency(uint32_t release_ts)
{
    uint32_t latency = timing_now() - release_ts;

    if ((heartbeat_diag.submit_count == 0U) || (latency < heartbeat_diag.submit_min)) {
        heartbeat_diag.submit_min = latency;
    }
    if (latency > heartbeat_diag.submit_max) {
        heartbeat_diag.submit_max = latency;
    }
    heartbeat_diag.submit_sum = heartbeat_diag.submit_sum + latency;
    heartbeat_diag.submit_count = heartbeat_diag.submit_count + 1U;
}

static void CanTxTask(void *arg)
{
    hb_frame_t frame;
    uint8_t mb;

    (void)arg;

    for (;;) {
        /* Nothing to send: block. Implements: HB-TX-003 */
        (void)xQueueReceive(can_tx_queue, &frame, portMAX_DELAY);

        /* Wait for a free mailbox, but not for ever */
        if (xSemaphoreTake(mailbox_sem, pdMS_TO_TICKS(CAN_TX_MAILBOX_TIMEOUT_MS)) != pdTRUE) {
            abort_pending();
            if (xSemaphoreTake(mailbox_sem, 0U) != pdTRUE) {
                /* Every mailbox was finishing a frame on the bus: this one
                 * gives way. */
                heartbeat_diag.msg[frame.msg].aborted =
                    heartbeat_diag.msg[frame.msg].aborted + 1U;
                continue;
            }
        }

        mb = claim_mailbox(frame.msg);
        record_submit_latency(frame.release_ts);
        flexcan0_send(mb, frame.id, frame.dlc, frame.data);

        heartbeat_diag.can_tx_stack_free_min =
            (uint32_t)uxTaskGetStackHighWaterMark(NULL);
    }
}

void can_tx_create(void)
{
    can_tx_queue = xQueueCreateStatic(CAN_TX_QUEUE_LENGTH, sizeof(hb_frame_t),
                                      can_tx_queue_storage, &can_tx_queue_buf);
    configASSERT(can_tx_queue != NULL);

    mailbox_sem = xSemaphoreCreateCountingStatic(CAN_TX_MAILBOX_COUNT,
                                                 CAN_TX_MAILBOX_COUNT,
                                                 &mailbox_sem_buf);
    configASSERT(mailbox_sem != NULL);

    can_tx_handle = xTaskCreateStatic(CanTxTask, "CanTx", CAN_TX_STACK_WORDS,
                                      NULL, CAN_TX_PRIORITY, can_tx_stack,
                                      &can_tx_tcb);
    configASSERT(can_tx_handle != NULL);
}
