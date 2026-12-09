# Architecture

HeartBeatCAN is a DEVKIT-MPC5744P demonstration. No ASIL was assigned. The new code uses one exit path per function, no dynamic memory, no recursion, and a documented shared word. That is a method choice. It is not an ASIL assignment and it is not an ISO 26262 compliance claim.

## Tasks

| Task | Priority | Block | Work |
| --- | --- | --- | --- |
| canhb | 4 | until the next absolute deadline | four CAN counters |
| led | 2 | 2 ms, `xTaskDelayUntil` | phase and PWM duty |
| pot | 1 | 20 ms, then an ADC notification with a 2 ms timeout | frequency word |
| idle | 0 | `wait` | nothing |

There is no CAN service task. The heartbeat task is the only writer of the transmit mailboxes. The CAN interrupts clear flags and store timestamps.

All three application tasks and the idle task are created with static memory. The link fails if `malloc`, `calloc`, `realloc`, `free`, `pvPortMalloc`, `vPortFree`, or a FreeRTOS heap object is present. That is HBC-T010.

## Time

The logical tick is 1 ms. Nothing programs a periodic tick. STM_0 channel 0 raises one interrupt at the next deadline, including while a lower-priority task is running. The idle path only waits. See `docs/kernel-delta.md` and `docs/timing.md`.

`vTaskDelay` and `xTaskDelayUntil` are the blocking APIs. HBC-T016 on the host checks that a counter is not serviced before its deadline and is serviced on that deadline. On the target, the LED task and the pot task block on those APIs, and the pot task also blocks in `ulTaskNotifyTake` with a timeout.

## Shared data

`led_frequency_q16` is the one shared application word. The pot task writes it. The LED task reads it. It is an aligned `volatile uint32_t`. A store of that width is one access on this core, so the reader does not observe a torn value.

`hbc_diag` is written by the heartbeat task, the pot task, and the CAN and STM interrupts. Each series has one writer. The summary is written only by the pot task.

The ADC sample is written by the ADC interrupt and read by the pot task after the notification.

## Counters

One task owns four absolute deadlines, 1000 ms, 500 ms, 100 ms, and 50 ms, from a common origin. The next deadline is the previous deadline plus the period. A late wake sends one frame, adds every missed period to the counter and to the deadline, and records the overrun. It does not emit a burst. The first release sends the initial value. Payloads are little-endian byte stores. Coincident releases go out in identifier order on four mailboxes. A mailbox that is still busy counts a skip. That frame is not retried.
