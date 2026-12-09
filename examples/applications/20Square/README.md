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
