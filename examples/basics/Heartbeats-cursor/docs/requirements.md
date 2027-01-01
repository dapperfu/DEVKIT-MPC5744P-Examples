# Heartbeats requirements

Requirements of the Heartbeats example (`examples/basics/Heartbeats-cursor`).
FreeRTOS on the DEVKIT-MPC5744P sends four counters on FlexCAN_0 and blinks
the three channels of the RGB LED. Every task, queue and semaphore is
allocated statically.

Code that satisfies a requirement carries an `Implements: <ID>` comment. A
test that checks one carries `Verifies: <ID>`.

The CAN identifiers, the 500 kbit/s bit rate, the big-endian payloads, the
initial counter values, the 1 kHz tick, the task priorities and the 50
percent duty cycles are the specification's defaults. They are not measured
properties of a board.

References:

- MPC5744P Reference Manual, MPC5744PRM Rev. 6, chapter 45 (FlexCAN) and
  Table 7-20 (interrupt vectors, as cited by the vector table, Rev. 5.1).
  The manual PDF is not in this repository, so comments name the chapter
  and the table rather than an unchecked page.
- DEVKIT-MPC5744P Rev. E1 schematic, SCH-29333, sheet 9 (RGB LED) and
  sheet 11 (MC33FS6522 PowerSBC and the CAN transceiver).
- Header pins: `reference/DEVKIT-MPC5744P_RevE1_Headers.md`.

## System

| ID | Requirement |
| --- | --- |
| HB-SYS-001 | One ELF image shall run unchanged on the board and in the QEMU `devkit-mpc5744p` machine. |
| HB-SYS-002 | The image shall build with the LLVM e200 toolchain (`make`) and with NXP GCC (`make TOOLCHAIN=gcc`). |
| HB-SYS-003 | Startup (`platform/MPC5744P/Startup_Code/startup.S`) sets up RAM and turns off SWT0. `main` then sets the exception vectors and the INTC, gates peripheral clocks and switches to the 160 MHz PLL, drives the RGB pads off, starts FlexCAN_0, creates the static queue and the tasks, and starts the scheduler. The FCCU stays in its reset state. |
| HB-SYS-004 | The application shall not program the lockstep checker core. It runs on core 0 only. |

## CAN messages

| ID | Requirement |
| --- | --- |
| HB-CAN-001 | Frames shall be classical CAN data frames with 11-bit identifiers on FlexCAN_0 (PB0 TX, PB1 RX) at 500 kbit/s. |
| HB-CAN-002 | `Heartbeat_U8_Inc`: identifier 0x104, DLC 1, every 1000 ms. |
| HB-CAN-003 | `Heartbeat_U8_Dec`: identifier 0x105, DLC 1, every 2000 ms. |
| HB-CAN-004 | `Heartbeat_U16_Inc`: identifier 0x102, DLC 2, every 100 ms. |
| HB-CAN-005 | `Heartbeat_U32_Inc`: identifier 0x101, DLC 4, every 10 ms. |
| HB-CAN-006 | Each payload shall be the counter in big-endian byte order, written with shifts. No structure overlay, pointer cast, or reliance on the CPU byte order. |
| HB-CAN-007 | A higher rate shall use a lower identifier. Mailbox arbitration shall prefer the lowest identifier (`CTRL1[LBUF] = 0`). |
| HB-CAN-008 | The four messages together average 111.5 frames/s: 6690 frames in a 60 s half-open window. |

## Counters

| ID | Requirement |
| --- | --- |
| HB-CNT-001 | Each producer shall send the current value, then step the counter. |
| HB-CNT-002 | Stepping shall be unsigned modulo arithmetic: 255 to 0, 0 to 255, 65535 to 0, and 4294967295 to 0. |
| HB-CNT-003 | Initial values shall be 0, 0, 0 and 255, held in `heartbeat_counters`, so a test can patch a copy of the ELF and start near a boundary. |
| HB-CNT-004 | A counter shall advance on every scheduled release, whether or not the frame was queued or sent. |

## RGB LED

| ID | Requirement |
| --- | --- |
| HB-LED-001 | Red (PC11) shall toggle every 500 ms: 1 Hz, 50 percent duty. |
| HB-LED-002 | Green (PC12) shall toggle every 250 ms: 2 Hz, 50 percent duty. |
| HB-LED-003 | Blue (PC13) shall toggle every 125 ms: 4 Hz, 50 percent duty. |
| HB-LED-004 | The pads are active low (SCH-29333 sheet 9). All three shall be off before the scheduler starts. |
| HB-LED-005 | Each colour shall have its own task and shall keep blinking when CAN transmission fails. |
| HB-LED-006 | Tasks shall toggle the pins. No hardware PWM. |
| HB-LED-007 | PA0, PA1 and PA2 shall copy the red, green and blue pad levels. |

## FreeRTOS

| ID | Requirement |
| --- | --- |
| HB-RTOS-001 | The kernel shall be preemptive, with a 1000 Hz tick from PIT_0 channel 0 and 8 priorities. |
| HB-RTOS-002 | Tasks: `CanTxTask` priority 6, `HeartbeatU32Task` 5 every 10 ms, `HeartbeatU16Task` 4 every 100 ms, the three LED tasks priority 3 every 125, 250 and 500 ms, the two uint8 tasks priority 2 every 1000 and 2000 ms, idle priority 0. |
| HB-RTOS-003 | Periodic tasks shall wait with `xTaskDelayUntil()` from tick 0, so execution time does not accumulate as drift. |
| HB-RTOS-004 | Application delays shall come from FreeRTOS. No busy-wait, cycle-count loop, or peripheral poll used as a clock. No LED PWM. |
| HB-RTOS-005 | A release for which `xTaskDelayUntil()` returns false shall count as a missed deadline. |
| HB-RTOS-006 | Stack overflow method 2, the idle hook, and the trace facility shall be enabled. |

## Static memory

| ID | Requirement |
| --- | --- |
| HB-MEM-001 | `configSUPPORT_STATIC_ALLOCATION` 1, `configSUPPORT_DYNAMIC_ALLOCATION` 0, `configTOTAL_HEAP_SIZE` 0. No `heap_1.c` through `heap_5.c` shall be compiled. |
| HB-MEM-002 | Every application task shall be created with `xTaskCreateStatic()`. The idle task shall use `vApplicationGetIdleTaskMemory()`. Software timers are off. |
| HB-MEM-003 | The transmit queue shall be `xQueueCreateStatic()`. The free-mailbox semaphore shall be `xSemaphoreCreateCountingStatic()`. |
| HB-MEM-004 | `malloc`, `calloc`, `realloc`, `free`, `pvPortMalloc` and `vPortFree` shall not be in the linked image. The build shall fail when one is. |
| HB-MEM-005 | Every build shall write the linker map and a RAM report: task stacks and control blocks, queue storage, kernel objects, `.data`, `.bss`, the startup stack, and SRAM used and remaining. |
| HB-MEM-006 | Each task's stack high-water mark shall be stored in RAM during a run. |

## CAN transmission

| ID | Requirement |
| --- | --- |
| HB-TX-001 | `CanTxTask` shall be the only writer of FlexCAN_0 transmit mailboxes. |
| HB-TX-002 | Producers shall queue frames with a zero timeout. A full queue shall drop the frame, count the overflow, and still step the counter. |
| HB-TX-003 | `CanTxTask` shall block on the queue while it is empty, and on a counting semaphore of free mailboxes given by the transmit-complete interrupt. It shall not busy-wait. |
| HB-TX-004 | If no mailbox frees within `HEARTBEAT_TX_TIMEOUT_MS`, `CanTxTask` shall abort the pending mailboxes and continue. |
| HB-TX-005 | Diagnostics shall count releases and missed deadlines; frames queued, submitted, sent, dropped and aborted; the queue high-water mark; FlexCAN error and bus-off events; and the last `ESR1` and `ECR`. |

## Timing

| ID | Requirement |
| --- | --- |
| HB-TIM-001 | PIT_0 channel 1 shall free-run at 40 MHz as a stamp. It shall not interrupt and shall not delay a task. |
| HB-TIM-002 | Each periodic task shall record the interval since its previous release and the phase error from the ideal release tick. |
| HB-TIM-003 | Mailbox-submission latency shall be recorded separately from time on the wire. |

## DBC

| ID | Requirement |
| --- | --- |
| HB-DBC-001 | `Heartbeats-cursor.dbc` shall describe the four messages, sender `MPC5744P`, one big-endian unsigned `Counter` each, and `GenMsgCycleTime`, so a CAN tool can decode the payloads. |

## Board

| ID | Requirement |
| --- | --- |
| HB-BRD-001 | Both board revisions use FlexCAN_0 on PB0/PB1. Rev E routes those pads through the PowerSBC transceiver, which needs 12 V at the barrel jack. This repository has no Rev B standby GPIO; the README states that electrical difference. |

## Acceptance

| ID | Requirement |
| --- | --- |
| HB-ACC-001 | In a 60 s half-open window on a healthy bus: 60, 30, 600 and 6000 frames of 0x104, 0x105, 0x102 and 0x101; 6690 total; no other identifier; no wrong DLC; no counter gap; no queue overflow; no missed release. |
| HB-ACC-002 | Over 60 s the LEDs shall be 1 Hz, 2 Hz and 4 Hz at 50 percent duty, with 120, 240 and 480 edges. |
| HB-ACC-003 | Task-release jitter under nominal load shall be within 1 ms. One tick is the resolution of that check. |
| HB-ACC-004 | A measurement on a board remains an open gate until the result is written into `docs/verification.md`. |
