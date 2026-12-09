/*
 * heartbeat_diag.c - release timing, mailbox latency and CAN error counts.
 *
 * PIT_0 channel 1 free-runs at the 40 MHz PBRIDGE clock. It does not
 * interrupt and it is not a delay. Channel 0 remains the FreeRTOS tick.
 *
 * Implements: HB-RTOS-005, HB-TIM-001, HB-TIM-002, HB-TIM-003, HB-TX-005, HB-MEM-006
 */
#include "derivative.h"
#include "heartbeats.h"

void heartbeat_timebase_start(void)
{
    if (PIT_0.TIMER[1].TCTRL.B.TEN != 0U) {
        return;
    }
    /* Same module enable the tick uses: timers freeze in debug. */
    PIT_0.MCR.R = 0x00000001UL;
    PIT_0.TIMER[1].LDVAL.R = 0xFFFFFFFFUL;
    PIT_0.TIMER[1].TFLG.R = 1UL;
    PIT_0.TIMER[1].TCTRL.R = 0x00000001UL; /* TEN, interrupt off */
}

uint32_t heartbeat_pit_now(void)
{
    return PIT_0.TIMER[1].CVAL.R;
}

unsigned heartbeat_message_index(uint16_t id)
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

void heartbeat_note_release(heartbeat_task_id_t id,
                            int delayed,
                            uint32_t period_ms,
                            uint32_t pit_now,
                            uint32_t pit_prev,
                            int have_prev,
                            int32_t phase_ticks)
{
    volatile heartbeat_task_diag_t *task = &heartbeat_diag.task[id];

    if (task->releases == 0U) {
        task->phase_min_ticks = phase_ticks;
        task->phase_max_ticks = phase_ticks;
    } else {
        if (phase_ticks < task->phase_min_ticks) {
            task->phase_min_ticks = phase_ticks;
        }
        if (phase_ticks > task->phase_max_ticks) {
            task->phase_max_ticks = phase_ticks;
        }
    }
    task->phase_last_ticks = phase_ticks;
    task->releases++;
    if (delayed == 0) {
        task->missed++;
    }

    if (have_prev != 0) {
        uint32_t elapsed = pit_prev - pit_now;
        int64_t nominal = (int64_t)period_ms * (int64_t)(HEARTBEAT_PIT_HZ / 1000UL);
        int64_t deviation = (int64_t)elapsed - nominal;
        uint64_t magnitude;

        if ((task->periods == 0U) || (elapsed < task->period_min_pit)) {
            task->period_min_pit = elapsed;
        }
        if (elapsed > task->period_max_pit) {
            task->period_max_pit = elapsed;
        }
        task->period_dev_sum += deviation;
        magnitude = (deviation < 0) ? (uint64_t)(-deviation) : (uint64_t)deviation;
        task->period_dev_sumsq += magnitude * magnitude;
        task->periods++;
    }
}

void heartbeat_note_latency(unsigned msg, uint32_t latency_pit)
{
    volatile heartbeat_msg_diag_t *item;

    if (msg >= HEARTBEAT_MSG_COUNT) {
        return;
    }
    item = &heartbeat_diag.msg[msg];
    if ((item->latency_samples == 0U) || (latency_pit < item->latency_min_pit)) {
        item->latency_min_pit = latency_pit;
    }
    if (latency_pit > item->latency_max_pit) {
        item->latency_max_pit = latency_pit;
    }
    item->latency_sum_pit += latency_pit;
    item->latency_samples++;
}
