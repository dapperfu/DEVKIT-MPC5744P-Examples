# 20Square requirements

Twenty concurrent square waves on the DEVKIT-MPC5744P Rev E: ten autonomous
FlexPWM outputs and ten CPU-driven GPIO outputs, measured on the board and on
the emulator e200-rs with one analysis pipeline.

Code that satisfies a requirement carries `Implements: <ID>`; a test that
checks one carries `Verifies: <ID>`.

## System

| ID | Requirement |
| --- | --- |
| SQ-SYS-001 | One ELF image SHALL run unchanged on the board and on the emulator e200-rs (`e200-sim`, board `DEVKIT-MPC5744P`). |
| SQ-SYS-002 | The image SHALL build with the LLVM e200 toolchain and with NXP GCC. |
| SQ-SYS-003 | `main()` SHALL initialise vectors and INTC, clocks (160 MHz system and MOTC), STM, GPIO, FlexPWM, then the selected GPIO mode and optional FreeRTOS scheduler. |
| SQ-CTL-001 | Mode, stage, workload and priority scheme SHALL live in an SRAM control block with defaults mode A, stage 0, idle. |

## Clocks

| ID | Requirement |
| --- | --- |
| SQ-CLK-001 | `system160mhz()` SHALL provide a 160 MHz system clock and 40 MHz PBRIDGE. |
| SQ-CLK-002 | MOTC_CLK SHALL be PLL0 PHI with `AC0_DC0` DIV=0 (160 MHz); programmed values SHALL be recorded in stats. |

## FlexPWM

| ID | Requirement |
| --- | --- |
| SQ-PWM-001 | Ten FlexPWM outputs SHALL use the Rev E pins in `reference/pinmux.md`. |
| SQ-PWM-002 | Periods SHALL be 40, 80, 160, 320, 640, 1280 MOTC counts with inclusive INIT..VAL1 maths. |
| SQ-PWM-003 | Outputs SHALL be edge-aligned, independent A/B, no dead time, no FlexPWM interrupts, no DMA. |
| SQ-PWM-004 | Registers SHALL load through LDOK; each instance SHALL start with one RUN write. |
| SQ-PWM-005 | After RUN, software SHALL NOT touch FlexPWM; outputs continue under CPU load. |

## GPIO and modes

| ID | Requirement |
| --- | --- |
| SQ-GPIO-001 | Ten GPIO pads SHALL form a 10-bit binary counter (GPIO10 = bit 0). |
| SQ-GPIO-002 | PF8 SHALL pulse high for the GPIO ISR duration (diagnostic, not one of the twenty). |
| SQ-MODE-001 | Modes A–E SHALL produce the same nominal waveforms. |
| SQ-MODE-A | Mode A SHALL busy-wait on STM without the scheduler. |
| SQ-MODE-B | Mode B SHALL use a PIT IRQ binary counter. |
| SQ-MODE-C | Mode C SHALL notify one static FreeRTOS task from the PIT IRQ. |
| SQ-MODE-D | Mode D SHALL notify ten static FreeRTOS tasks; equal and distinct priorities. |
| SQ-MODE-E | Mode E SHALL write GPIOs from the PIT IRQ with counted bus stores. |

## On-board LED smoke test

| ID | Requirement |
| --- | --- |
| SQ-LED-001 | The red LED of D7 (PC11) SHALL beat at 1 Hz in the Linux heartbeat pattern: lit 0-70 ms and 250-320 ms of each 1000 ms period. |
| SQ-LED-002 | Superseded by SQ-LED-004. (The blue LED of D7 (PC13) SHALL beat at 2 Hz in the same pattern: lit 0-70 ms and 125-195 ms of each 500 ms period. Green (PC12) SHALL stay dark.) |
| SQ-LED-003 | In modes B-E a static FreeRTOS task released every 1 ms tick (1 kHz) SHALL set the LEDs; in mode A the busy-wait loop SHALL poll PIT_0 channel 3 at 1 kHz without an interrupt. |
| SQ-LED-004 | Supersedes SQ-LED-002. The blue LED of D7 (PC13) SHALL follow the potentiometer RV1 (ADC_1 channel 6, PE12, converted continuously): every 10 ms, lit for round(result x 10 / 4095) ms from the start of the 10 ms. Green (PC12) SHALL stay dark. |

## PIT / RTOS / bench

| ID | Requirement |
| --- | --- |
| SQ-PIT-001 | PIT channel 0 is the FreeRTOS tick; channel 1 is the GPIO timebase. |
| SQ-PIT-003 | PIT channel 2 is the contention interrupt; channel 3 is the mode A heartbeat timer, polled. |
| SQ-PIT-002 | Requested and actual IRQ rates SHALL both be reported; silent rounding is forbidden. |
| SQ-RTOS-001 | FreeRTOS SHALL use static allocation only; tickless idle off; preemption on. |
| SQ-TIM-001 | STM_0 SHALL provide the latency timebase. |
| SQ-BENCH-001 | BENCH-001..015 SHALL measure CPU utilisation with STM. |

## Analysis / SIL

| ID | Requirement |
| --- | --- |
| SQ-ANA-001 | One jitter implementation SHALL serve physical and SIL captures. |
| SQ-ANA-002 | SIL pin timestamps SHALL be guest virtual time before IPC. |
| SQ-ANA-003 | Physical vs SIL correlation SHALL share channel names. |
| SQ-ANA-004 | Deterministic SIL virtual-time captures SHALL be bit-identical across runs. |
| SQ-ANA-005 | Reports SHALL be HTML, CSV and JSON. |
| SQ-SIL-001 | `make sil-test` SHALL skip with an explicit reason when `e200-sim` is absent. |
