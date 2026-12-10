/*
 * @file heartbeat.c
 * @brief One task, four absolute CAN deadlines.
 *
 * Spec sections 2 and 6. The task is the only mailbox writer. The CAN
 * interrupts do not submit frames. Verifies: HBC-T001 through HBC-T006,
 * HBC-T013, HBC-T014.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "diagnostics.h"
#include "flexcan.h"
#include "heartbeat.h"
#include "stm.h"

static void heartbeat_task(void *argument)
{
    hbc_counter_t slots[HBC_SLOT_COUNT];
    hbc_frame_t frames[HBC_SLOT_COUNT];
    TickType_t now;
    TickType_t wake;
    uint32_t next;
    uint32_t count;
    uint32_t i;
    int32_t remain;
    int submitted;

    (void)argument;
    hbc_counters_init(slots);

    for (;;) {
        now = xTaskGetTickCount();
        count = hbc_counters_service(slots, HBC_SLOT_COUNT, now, frames,
                                     HBC_SLOT_COUNT);
        for (i = 0U; i < count; i++) {
            diag_release(frames[i].slot, stm_now());
            if (frames[i].missed != 0U) {
                diag_overrun(frames[i].slot, frames[i].missed);
            }
            submitted = flexcan_submit(frames[i].slot, frames[i].can_id,
                                       frames[i].data, frames[i].dlc);
            if (submitted != FLEXCAN_OK) {
                /* The counter already moved. The missed frame is not
                 * retried and it is not held for a burst. */
            }
        }

        next = hbc_next_deadline(slots, HBC_SLOT_COUNT);
        remain = (int32_t)(next - (uint32_t)now);
        if (remain > 0) {
            wake = now;
            (void)xTaskDelayUntil(&wake, (TickType_t)remain);
        }
    }
}

void heartbeat_create_task(void)
{
    static StackType_t stack[HBC_STACK_HEARTBEAT];
    static StaticTask_t tcb;

    (void)xTaskCreateStatic(heartbeat_task, "canhb", HBC_STACK_HEARTBEAT,
                            NULL, HBC_PRIO_HEARTBEAT, stack, &tcb);
}
