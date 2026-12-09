# Heartbeat requirements

Requirements of the Heartbeat example (`examples/basics/Heartbeat`): FreeRTOS
on the DEVKIT-MPC5744P sends four counters on FlexCAN_0 and blinks the three
channels of the RGB LED, all from statically allocated tasks.

Each requirement has an ID. Code that satisfies one carries an
`Implements: <ID>` comment; a test that checks one carries `Verifies: <ID>`.
[verification.md](verification.md) maps each ID to its test.

The CAN identifiers, the 500 kbit/s bit rate, the big-endian payloads, the
initial counter values, the 1 kHz tick, the task priorities and the 50 % duty
cycles are design defaults from the specification. They are not measured
properties of a board.

References:

- MPC5744P Reference Manual, MPC5744PRM Rev. 6 (in the Rev. 6.1 set, 10/2017),
  quoted as "RM section, page". Page numbers are the printed page numbers of
  that manual.
- DEVKIT-MPC5744P Rev. E1 schematic, SCH-29333
  (`reference/DEVKIT-MPC5744P_RevE1_Schematic_SCH-29333.pdf`), sheet 9 (RGB
  LED D7), sheet 11 (MC33FS6522 SBC with the CAN transceiver).

## System

| ID | Requirement |
| --- | --- |
| HB-SYS-001 | One ELF image SHALL run unchanged on the board and in the QEMU `devkit-mpc5744p` machine. |
| HB-SYS-002 | The image SHALL build with the LLVM e200 toolchain (`make`, the repository default) and with NXP GCC (`make TOOLCHAIN=gcc`). |
| HB-SYS-003 | `main()` SHALL initialise, in this order: exception vectors and the INTC (software vector mode), peripheral clock gating and the 160 MHz system clock, the RGB LED pads (LEDs off), FlexCAN_0 and its pads, the timing instrumentation timer, the static CAN transmit queue and semaphore, the application tasks, then the scheduler. The start-up code (`platform/MPC5744P/Startup_Code/startup.S`) has already set up RAM and turned off the SWT watchdogs; the FCCU is left in its reset configuration, as in every example of this repository. |
| HB-SYS-004 | The application SHALL NOT program the checker core of the lockstep pair: it runs on core 0 only. |

## CAN messages

| ID | Requirement |
| --- | --- |
| HB-CAN-001 | All frames SHALL be sent on FlexCAN_0 (PB0 CAN0_TX, PB1 CAN0_RX) as classical CAN data frames with standard 11-bit identifiers at 500 kbit/s. |
| HB-CAN-002 | `Heartbeat_U8_Inc`: identifier 0x104, DLC 1, a `uint8_t` counter, every 1000 ms. |
| HB-CAN-003 | `Heartbeat_U8_Dec`: identifier 0x105, DLC 1, a `uint8_t` counter, every 2000 ms. |
| HB-CAN-004 | `Heartbeat_U16_Inc`: identifier 0x102, DLC 2, a `uint16_t` counter, every 100 ms. |
| HB-CAN-005 | `Heartbeat_U32_Inc`: identifier 0x101, DLC 4, a `uint32_t` counter, every 10 ms. |
| HB-CAN-006 | Each payload SHALL be the counter in big-endian (Motorola) byte order, written byte by byte with shifts: no structure overlay, pointer cast or reliance on the CPU's byte order. |
| HB-CAN-007 | A higher message rate SHALL have a lower identifier, so a higher arbitration priority, and the mailbox arbitration SHALL be by lowest identifier (CAN_CTRL1[LBUF] = 0). |
| HB-CAN-008 | The four messages together SHALL average 111.5 frames/s: 6690 frames in a 60 s window. |

## Counters

| ID | Requirement |
| --- | --- |
| HB-CNT-001 | Each producer SHALL send its counter's current value, then increment or decrement it. |
| HB-CNT-002 | Counters SHALL use unsigned modulo arithmetic: U8 increment 255 to 0, U8 decrement 0 to 255, U16 increment 65535 to 0, U32 increment 4294967295 to 0. |
| HB-CNT-003 | The initial values SHALL be U8 increment 0, U8 decrement 255, U16 increment 0, U32 increment 0, read at start-up from one constant structure (`heartbeat_initial_values`) so that a test can start a counter near its boundary in a copy of the image, without rebuilding. |
| HB-CNT-004 | A counter SHALL advance on every scheduled release of its task, whether or not its frame was queued or sent. |

## RGB LED

| ID | Requirement |
| --- | --- |
| HB-LED-001 | Red (PC11) SHALL toggle every 500 ms: 1 Hz, 50 % duty. |
| HB-LED-002 | Green (PC12) SHALL toggle every 250 ms: 2 Hz, 50 % duty. |
| HB-LED-003 | Blue (PC13) SHALL toggle every 125 ms: 4 Hz, 50 % duty. |
| HB-LED-004 | The LED pads are active low (schematic sheet 9: common anode on 3V3_SR2, cathodes through 270 ohm). All three SHALL be off (high) before the scheduler starts. |
| HB-LED-005 | Each colour SHALL be driven by its own task, so the colours mix independently, and SHALL keep blinking whatever happens on the CAN bus. |
| HB-LED-006 | The LEDs SHALL be toggled by software from RTOS tasks: no hardware PWM. |

## FreeRTOS

| ID | Requirement |
| --- | --- |
| HB-RTOS-001 | FreeRTOS SHALL run preemptively with a 1000 Hz tick (PIT_0 channel 0) and 8 priorities. |
| HB-RTOS-002 | Tasks and priorities SHALL be: `CanTxTask` 6 (event driven), `HeartbeatU32Task` 5 (10 ms), `HeartbeatU16Task` 4 (100 ms), `LedBlueTask`, `LedGreenTask`, `LedRedTask` 3 (125, 250, 500 ms), `HeartbeatU8IncTask`, `HeartbeatU8DecTask` 2 (1000, 2000 ms), idle 0. |
| HB-RTOS-003 | Every periodic task SHALL wait with `xTaskDelayUntil()` from one common epoch (tick 0), so that its releases do not drift by its execution time. |
| HB-RTOS-004 | Application timing SHALL come from FreeRTOS only: no busy-wait delays, cycle-counting loops or polling of a peripheral for time. |
| HB-RTOS-005 | A release that `xTaskDelayUntil()` reports as not delayed (the deadline had passed) SHALL be counted as a missed deadline. |
| HB-RTOS-006 | FreeRTOS SHALL check stack overflow (method 2), call an idle hook, and have the trace facility enabled. |

## Static memory

| ID | Requirement |
| --- | --- |
| HB-MEM-001 | `configSUPPORT_STATIC_ALLOCATION` 1, `configSUPPORT_DYNAMIC_ALLOCATION` 0, `configTOTAL_HEAP_SIZE` 0. No FreeRTOS heap file (`heap_1.c` to `heap_5.c`) SHALL be compiled. |
| HB-MEM-002 | Every task SHALL be created with `xTaskCreateStatic()` from its own compile-time sized stack and `StaticTask_t`. The idle task's memory SHALL come from `vApplicationGetIdleTaskMemory()`. Software timers are off, so there is no timer task. |
| HB-MEM-003 | The CAN transmit queue SHALL be created with `xQueueCreateStatic()` and the mailbox semaphore with `xSemaphoreCreateCountingStatic()`. |
| HB-MEM-004 | `malloc`, `calloc`, `realloc`, `free`, `pvPortMalloc` and `vPortFree` SHALL NOT be in the linked image. The build SHALL fail when one is. |
| HB-MEM-005 | Every build SHALL write the linker map and a RAM report: each task's stack and TCB, the queue storage, kernel memory, application `.data` and `.bss`, the start-up/interrupt stack, total and remaining RAM. |
| HB-MEM-006 | Each task's stack high-water mark SHALL be measured at run time and be readable from RAM. |

## CAN transmission

| ID | Requirement |
| --- | --- |
| HB-TX-001 | `CanTxTask` SHALL be the only code that writes FlexCAN_0 transmit mailboxes. |
| HB-TX-002 | Producers SHALL put frames into a static queue without blocking. A full queue SHALL drop the frame and count an overflow. |
| HB-TX-003 | `CanTxTask` SHALL block on the queue while it is empty, and on a counting semaphore of free transmit mailboxes, which the transmit-complete interrupt gives back. It SHALL NOT busy-wait. |
| HB-TX-004 | When no mailbox frees within `CAN_TX_MAILBOX_TIMEOUT_MS`, `CanTxTask` SHALL take back the pending mailboxes (inactivation, RM 45.4.6.2, p. 1380), count them as aborted, and go on with the queue. |
| HB-TX-005 | Diagnostics SHALL count: releases and missed deadlines per task; frames queued, sent, dropped on overflow and aborted, per message; the queue high-water mark; FlexCAN error interrupts, bus-off events and the last CAN_ECR. |

## Timing instrumentation

| ID | Requirement |
| --- | --- |
| HB-TIM-001 | PIT_0 channel 1 SHALL run free at 40 MHz (25 ns) as a time stamp counter. It SHALL raise no interrupt and SHALL NOT be used to time anything. |
| HB-TIM-002 | Each periodic task SHALL record, per release: the period since its previous release (minimum, maximum, sum and sum of squares of the deviation from nominal) and the phase error from its ideal release time (last, minimum, maximum). |
| HB-TIM-003 | `CanTxTask` SHALL record the latency from a producer's release to the mailbox write (minimum, maximum, sum), separately from bus transmission, which it cannot see. |

## DBC

| ID | Requirement |
| --- | --- |
| HB-DBC-001 | `dbc/heartbeats.dbc` SHALL describe the four messages, sender node `MPC5744P`, one big-endian unsigned `Counter` signal each, and their `GenMsgCycleTime`. |

## Board

| ID | Requirement |
| --- | --- |
| HB-BRD-001 | The CAN path SHALL be selected by `BOARD_REV` (`E`, the default, or `B`). Rev. E routes FlexCAN_0 through J174 to the MC33FS6522 SBC transceiver, which needs 12 V at the barrel jack. Rev. B has a separate transceiver. |

## Acceptance

| ID | Requirement |
| --- | --- |
| HB-ACC-001 | In a 60 s half-open window after start-up on a healthy bus: 60 frames 0x104, 30 frames 0x105, 600 frames 0x102, 6000 frames 0x101, 6690 in total; no other identifier; no wrong DLC; no counter discontinuity; no queue overflow; no missed release. |
| HB-ACC-002 | Over 60 s each LED SHALL have its frequency (red 1 Hz, green 2 Hz, blue 4 Hz), 50 % duty, 60/120/240 cycles and 120/240/480 edges. |
| HB-ACC-003 | Task release jitter under nominal load SHALL be within 1 ms. |
| HB-ACC-004 | Physical verification on a board stays an open gate until measured results are recorded in `docs/verification.md`. |
