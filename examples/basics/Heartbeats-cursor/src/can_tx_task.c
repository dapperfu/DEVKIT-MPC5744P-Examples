/*
 * can_tx_task.c - the only task that submits FlexCAN_0 mailboxes.
 *
 * Producers queue a frame and return. This task blocks on that queue, then
 * on a free mailbox. A full queue does not block the producer.
 *
 * Implements: HB-TX-001, HB-TX-002, HB-TX-003, HB-TX-004
 */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "heartbeats.h"
#include "flexcan0.h"

static uint8_t heartbeat_tx_queue_storage[HEARTBEAT_TX_QUEUE_LENGTH * sizeof(heartbeat_frame_t)];
static StaticQueue_t heartbeat_tx_queue_tcb;
static QueueHandle_t tx_queue;

void heartbeat_can_init(void)
{
    flexcan0_init();
    tx_queue = xQueueCreateStatic(HEARTBEAT_TX_QUEUE_LENGTH,
                                   sizeof(heartbeat_frame_t),
                                   heartbeat_tx_queue_storage,
                                   &heartbeat_tx_queue_tcb);
    configASSERT(tx_queue != NULL);
}

static unsigned message_index(uint16_t id)
{
    switch (id) {
    case HEARTBEAT_CAN_U32_ID:
        return HEARTBEAT_MSG_U32;
    case HEARTBEAT_CAN_U16_ID:
        return HEARTBEAT_MSG_U16;
    case HEARTBEAT_CAN_U8_INC_ID:
        return HEARTBEAT_MSG_U8_INC;
    case HEARTBEAT_CAN_U8_DEC_ID:
        return HEARTBEAT_MSG_U8_DEC;
    default:
        return HEARTBEAT_MSG_COUNT;
    }
}

int heartbeat_queue_frame(const heartbeat_frame_t *frame)
{
    unsigned msg = message_index(frame->id);
    UBaseType_t waiting;

    if (xQueueSend(tx_queue, frame, 0U) != pdPASS) {
        if (msg < HEARTBEAT_MSG_COUNT) {
            heartbeat_diag.msg[msg].dropped++;
        }
        heartbeat_diag.queue_overflow++;
        return -1;
    }

    if (msg < HEARTBEAT_MSG_COUNT) {
        heartbeat_diag.msg[msg].queued++;
    }
    waiting = uxQueueMessagesWaiting(tx_queue);
    if (waiting > heartbeat_diag.queue_high_water) {
        heartbeat_diag.queue_high_water = (uint32_t)waiting;
    }
    return 0;
}

void CanTxTask(void *arg)
{
    heartbeat_frame_t frame;

    (void)arg;

    for (;;) {
        if (xQueueReceive(tx_queue, &frame, portMAX_DELAY) != pdPASS) {
            continue;
        }
        (void)flexcan0_submit(&frame);
    }
}
