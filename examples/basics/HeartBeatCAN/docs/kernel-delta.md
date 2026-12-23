# Kernel delta

FreeRTOS V11.2.0 is unqualified third-party software. `FreeRTOS/tasks.c` and `port/port.c` are copies of the Hello_World_FreeRTOS V11.2.0 files with the edits below. The shared tree is not modified. This fork is not a qualification and it is not an ISO 26262 compliance claim.

The forked kernel and the shared port stay in the upstream C dialect. New application files are C89 in form. `stdint.h` is included because the counter types and the MCU headers use it.

## tasks.c

Four edits, and no others:

1. `xTaskAdvanceTicks(TickType_t xTicks)` is defined after `xTaskCatchUpTicks`. From the STM interrupt it adds `xTicks` to `xTickCount`, switches the delayed lists when the count wraps to 0, and unblocks every delayed task whose wake time is at or before the new tick. A wake at tick N is not ready at N-1 and is ready at N. `vTaskStepTick` cannot cross `xNextTaskUnblockTime`. `xTaskCatchUpTicks` suspends the scheduler, so it cannot run from the interrupt.

   While the scheduler is suspended the gap is written into `xPendedTicks` when it is larger than the value already stored. It is not added. The gap is already the whole distance from the kernel tick to the hardware tick, so adding it twice would move time twice. `xTaskResumeAll` then applies those ticks.

2. `prvResetNextTaskUnblockTime` calls `freertos_tickless_deadline_changed` at the end. Timeouts and early wakes go through that function; new delays do not (edit 4). The hook programs the STM compare. It does not advance the tick and it does not enable interrupts.

3. After `xTaskResumeAll` has applied `xPendedTicks`, it calls `prvResetNextTaskUnblockTime` again. `xTaskIncrementTick` updates the next wake time itself and does not call that function, so without the second call the compare would stay disarmed after a wake that happened during the idle `wait`.

4. `prvAddCurrentTaskToDelayedList` calls `freertos_tickless_deadline_changed` after it moves `xNextTaskUnblockTime` earlier, at both places it does so. Upstream updates the next wake time inline there and does not go through `prvResetNextTaskUnblockTime`, so `vTaskDelay` and `xTaskDelayUntil` never armed the compare: every task ran once at tick 0 and then nothing woke it.

`portMAX_DELAY` (`0xFFFFFFFF`) means no task is waiting. The compare for that value is an intermediate re-arm, not a task wake. A real delay that lands on that one tick value is armed the same way and is taken when the intermediate compare fires.

The kernel tick is 32 bits. It wraps about 49.7 days after the scheduler starts. That limit is the FreeRTOS tick width. The STM wrap is separate and is covered by the high word in `tickless_time.c`.

## port.c

`xPortStartScheduler` does not enable PIT_0 channel 0 and does not enable vector 226. It calls `freertos_tickless_start`, which enables STM_0 channel 0 (vector 36) and a software interrupt (vector 1) for a deadline that is already due. `vPortTickISR` only asserts. The vector table sends vector 226 to `dummy`.

`portSUPPRESS_TICKS_AND_SLEEP` confirms that sleep is still allowed and executes `hbc_wait`. It does not step the tick. The compare interrupt has already stored the gap.

## Time base

`port/freertos_tickless.c` maps kernel tick T to `epoch + T * 40000`. The epoch is the STM count when the scheduler starts. STM_0 runs at the 40 MHz peripheral-bridge clock (`HBC_COUNTS_PER_TICK` is 40000). A compare more than 2^31 counts ahead is split so the high word of the free-running count is sampled before the 32-bit counter can wrap twice. After the compare register is written, the counter is read again. A compare that was crossed during the write is treated as due, because a compare left in the past waits for a full wrap (MPC5744PRM Rev. 6, Chapter 42).

The host tests in `tests/test_timebase.c` check the arm, the wrap, the crossed-write case, and the contract that a wake at tick N is not due at N-1. They do not link `tasks.c`. The same contract is what `xTaskAdvanceTicks` implements.
