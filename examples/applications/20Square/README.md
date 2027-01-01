# 20Square

Twenty concurrent square waves on the **DEVKIT-MPC5744P Rev E**: ten autonomous
FlexPWM outputs (4 MHz down to 125 kHz) and ten CPU-driven GPIO outputs
(1 Hz to 512 Hz at stage 0). The same ELF runs on the board and on the
emulator e200-rs.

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
make check                      # also mypy and the test on e200-rs
make bench                      # illustrative report skeleton (long matrix later)
```

`make sil-test` runs the image on e200-rs: the period of every FlexPWM output,
the ten GPIOs as a binary counter, and the two LEDs, all at the pins. It needs
`e200-sim` (<https://github.com/dapperfu/e200-emu-rs>) in `PATH` or
`E200_SIM=/path/to/e200-sim`, and skips with a reason without it.

## Pins

See [reference/pinmux.md](reference/pinmux.md). PWM01–PWM06 are behind level
translators; PWM07–PWM10 and all ten GPIOs are direct pads. PF8 (J6-05) is the
GPIO-ISR probe, not one of the twenty waves.

## Smoke test: heartbeat LED and potentiometer

Before any probe is connected, the on-board RGB LED D7 shows that the
board works, in every mode. It is not one of the twenty waves.

| LED | Pad | Shows | Lit |
| --- | --- | --- | --- |
| Red | PC11 | the program runs: a heartbeat at 1 Hz | 0-70 ms and 250-320 ms of each second |
| Blue | PC13 | the I/O works: brightness follows the potentiometer RV1 | 0-10 ms of every 10 ms, from the ADC |
| Green | PC12 | - | dark |

Red's pattern is Linux's heartbeat LED trigger
(`drivers/leds/trigger/ledtrig-heartbeat.c`): a 70 ms pulse, a second
70 ms pulse a quarter period later, then dark for the rest of the period.
Blue reads RV1 (ADC_1 channel 6, PE12) every 10 ms and is lit for
round(result x 10 / 4095) ms of the next 10 ms: dark at one end of the
pot, full at the other. `sq_heart_lit()` and `sq_pot_duty()` in
`src/heart_math.c` work from a millisecond count, so a late update cannot
shift them; `make unit-test` checks both.

Something runs at 1 kHz behind it:

- **Modes B-E:** a static FreeRTOS task (priority 3, above the load
  tasks), released on every 1 ms tick.
- **Mode A** has no scheduler and runs with interrupts off. Its busy-wait
  loop polls PIT_0 channel 3, a 1 kHz timer with no interrupt.

On e200-rs, mode A gives red pulses of exactly 70.0 ms and a
beat of exactly 1000 ms. With the potentiometer at 1229 of 4095
(3 ms), blue is lit 3 ms of every 10 ms . Requirements `SQ-LED-001`, `SQ-LED-003` and
`SQ-LED-004`.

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
