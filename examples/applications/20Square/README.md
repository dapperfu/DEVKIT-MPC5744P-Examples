# 20Square

Twenty concurrent square waves on the **DEVKIT-MPC5744P Rev E**: ten autonomous
FlexPWM outputs (4 MHz down to 125 kHz) and ten CPU-driven GPIO outputs
(1 Hz to 512 Hz at stage 0). The same ELF runs on the board and in the QEMU
`devkit-mpc5744p` SIL machine.

FlexPWM is the hardware timing reference. GPIO modes A–E compare bare-metal,
PIT-ISR, FreeRTOS, and parallel-write software paths under measured CPU load.

## Build

```bash
make
make TOOLCHAIN=gcc   # after make clean when switching
make flash
```

Static allocation only: the build fails if `malloc` / `pvPortMalloc` or a
FreeRTOS heap object appears in the image.

## Tests

```bash
make unit-test                  # FlexPWM maths, PIT quantise, jitter
make check QEMU_SRC=/path/to/qemu-powerpc-e200-eabi
make bench                      # illustrative report skeleton (long matrix later)
```

`make sil-test` skips with an explicit reason until the QEMU tree exposes
20Square pin-capture support (`plans/20square-pin-capture.md`).

## Pins

See [reference/pinmux.md](reference/pinmux.md). PWM01–PWM06 are behind level
translators; PWM07–PWM10 and all ten GPIOs are direct pads. PF8 (J6-05) is the
GPIO-ISR probe, not one of the twenty waves.

## Heartbeat LED

The on-board RGB LED D7 beats like a heart, so the board shows it is alive
in every mode. It is not one of the twenty waves.

| LED | Pad | Beat | Lit in each period |
| --- | --- | --- | --- |
| Red | PC11 | 1 Hz (1000 ms) | 0-70 ms and 250-320 ms |
| Blue | PC13 | 2 Hz (500 ms) | 0-70 ms and 125-195 ms |
| Green | PC12 | dark | - |

The pattern is Linux's heartbeat LED trigger
(`drivers/leds/trigger/ledtrig-heartbeat.c`): a 70 ms pulse, a second
70 ms pulse a quarter period later, then dark for the rest of the period.
`sq_heart_lit()` in `src/heart_math.c` computes it from a millisecond
count, so a late update cannot shift the beat; `make unit-test` checks it.

Something runs at 1 kHz behind it:

- **Modes B-E:** a static FreeRTOS task (priority 3, above the load
  tasks), released on every 1 ms tick.
- **Mode A** has no scheduler and runs with interrupts off. Its busy-wait
  loop polls PIT_0 channel 3, a 1 kHz timer with no interrupt.

In QEMU, modes A and C both give pulses of exactly 70.0 ms and beats of
exactly 1000 and 500 ms. Requirements `SQ-LED-001` to `SQ-LED-003`.

## Modes

| Mode | Implementation |
| --- | --- |
| A | Bare-metal STM busy-wait |
| B | PIT IRQ binary counter |
| C | PIT notifies one FreeRTOS task |
| D | PIT notifies ten FreeRTOS tasks |
| E | PIT IRQ parallel GPIO writes |

SRAM control block `sq_control` selects mode, frequency-sweep stage,
BENCH-001..015 workload and FreeRTOS priority scheme (defaults: A, stage 0, idle).

## Analysis

`analysis/jitter.py` is the only metric implementation for logic-analyzer CSV
and SIL binary captures. Reports land under `results/reports/` (gitignored).

## Requirements

[docs/requirements.md](docs/requirements.md) (`SQ-*` IDs).
