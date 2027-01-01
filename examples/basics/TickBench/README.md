# TickBench

DEVKIT-MPC5744P: does a tickless FreeRTOS kernel time tasks better than a
ticking one? The same four periodic tasks run in five builds that differ
only in how FreeRTOS keeps time. The comparison measures each release
against an exact grid. A smoke-test thread runs beside them, unmeasured:
the red LED beats like a heart at 1 Hz and the blue LED follows the
potentiometer, so a board with nothing connected shows it works. Every
build uses the unchanged FreeRTOS
V11.2.0 kernel and MPC5744P port of `../Hello_World_FreeRTOS`, with static
allocation only.

## The workload

| Task | Rate | Period | Priority | Pin |
| --- | --- | --- | --- | --- |
| `T3000` | 3000 Hz | 333.333 µs | 6 | - |
| `T1024` | 1024 Hz | 976.5625 µs | 5 | green, PC12: toggles |
| `T128` | 128 Hz | 7.8125 ms | 4 | - |
| `T100` | 100 Hz | 10 ms | 3 | - |

Priorities are rate monotonic. Each release stamps the time from PIT_0
channel 1 (25 ns) and toggles its pin, if it has one. It then does a fixed
busy loop (`BENCH_WORK_LOOPS`, 100 passes). `T100` has a period that is a
whole number of 1 ms ticks; the other three do not. `T3000` is faster than
a 1 kHz tick.

Release n of a task at rate r is due at `epoch + ceil(n × 40 MHz / r)`.
The epoch is tick 0, found from PIT_0 channel 0. Latency is the release
time minus that due time, so it shows a tick's quantisation as well as
scheduling delay.

### The smoke test: heartbeat and potentiometer

A fifth thread, `Heart` (`src/bench_heart.c`), runs in addition to the
workload. It is not measured: it records nothing in `bench_diag`, and at
priority 1 it is below every measured task. It is released 1000 times a
second the way the variant releases the workload (`xTaskDelayUntil`, or
the deadline timer) and sets two LEDs of D7 from its release number n,
which is n ms after the epoch:

- **Red (PC11)** beats like a heart at 1 Hz. The pattern is the one
  Linux's heartbeat LED trigger uses
  (`drivers/leds/trigger/ledtrig-heartbeat.c`): two 70 ms pulses, the
  second a quarter period after the first, then off for the rest of the
  period.
- **Blue (PC13)** follows the potentiometer RV1 (ADC_1 channel 6, PE12).
  Every 10 ms the thread reads the ADC, 0 to 4095, and lights blue for
  round(result × 10 / 4095) ms of the next 10 ms: dark at one end of the
  pot, full at the other.

| Time in each beat | Red LED |
| --- | --- |
| 0 to 70 ms | on ("lub") |
| 70 to 250 ms | off |
| 250 to 320 ms | on ("dub") |
| 320 to 1000 ms | off |

Both are functions of n alone (`bench_heart_lit()`, `bench_pot_duty()`),
so a late release cannot shift them. With nothing connected, a beating
red LED shows that the program runs and blue following the pot shows that
its I/O works. `T1024` toggles green at 512 Hz, which looks like a dim,
steady green.

## The variants

`make VARIANT=<name>` builds one variant; `make bench-build` builds all
five into `bench/`.

| Variant | Tick | Release | Idle |
| --- | --- | --- | --- |
| `tick1k` | 1 kHz | `xTaskDelayUntil`, ceil(n × 1000 / r) ticks | spins |
| `tick10k` | 10 kHz | `xTaskDelayUntil`, ceil(n × 10000 / r) ticks | spins |
| `idle1k` | 1 kHz | as `tick1k` | FreeRTOS tickless idle, `wait` |
| `timer1k` | 1 kHz | deadline timer, task notification | spins |
| `tickless` | 1 kHz, stopped while idle | deadline timer, task notification | tickless idle, `wait` |

**Deadline timer** (`src/bench_deadline.c`): PIT_0 channel 2 is set as a
one-shot timer for the earliest due release of any task. Its handler
notifies each task that is due, passing the release number, then sets the
timer for the next release. This is the hardware-triggered release that a
tickless kernel would use. In `tickless`, no task waits on the tick, so
the kernel always expects to be idle for a long time.

**Tickless idle** (`src/bench_idle.c`, `configUSE_TICKLESS_IDLE 2`):
1. When no task is due for two ticks, the idle task sets the tick channel
   as a one-shot timer for the next due tick and runs `wait`.
2. On wake-up it counts the ticks that went by on PIT_0 channel 1 and
   steps the kernel's tick count by those the tick handler missed.
3. It then restarts the tick on its original grid.

A wake-up is never lost. If an interrupt arrives between enabling
interrupts and the `wait`, its handler moves the saved PC past the `wait`
(`src/bench_isr.c`, `src/bench_wait.S`).

The FreeRTOS kernel itself is not changed. A truly tickless FreeRTOS would
be a fork, because delays and timeouts count ticks throughout `tasks.c`.
`tickless` is as close to one as an unmodified kernel gets.

## Results on e200-rs

Every figure, what the numbers say, and a table for the board results, is in
[RESULTS.md](RESULTS.md). They come from `make bench`: each variant runs on
the emulator for 12.5 s of virtual time, and the figures cover a 10 s window.
The images are built without optimisation, and the emulator is slower than the
chip, so the comparison between the variants counts, not the absolute times.

| Variant | Interrupts/s | Busy | T3000 latency, mean / max | T100 latency std | Missed releases | Host s per virtual s |
| --- | ---: | ---: | --- | ---: | ---: | ---: |
| `tick1k` | 1,000 | 24.0 % | 393.1 / 692.9 µs | 24.5 µs | 21,760 | 3.00 |
| `tick10k` | 10,000 | 41.8 % | 50.2 / 88.2 µs | 28.3 µs | 0 | 3.32 |
| `idle1k` | 1,000 | 24.3 % | 394.5 / 694.2 µs | 24.6 µs | 21,760 | 2.99 |
| `timer1k` | 4,976 | 41.8 % | 43.9 / 86.5 µs | 32.5 µs | 0 | 3.21 |
| `tickless` | 4,072 | 37.8 % | 61.1 / 107.0 µs | 36.0 µs | 0 | 1.97 |

- **Release timing comes from the deadline timer, not from stopping the
  tick.** `timer1k` times the rates that don't fit the tick best.
- **For a rate that fits the tick, the tick is best**, as `T100` shows.
- **A faster tick, or a deadline timer, costs CPU time**: 42 % instead of 24 %.
- **Tickless idle does nothing for this workload** (`idle1k`). With the
  deadline timer it does sleep, at the price of about 17 µs of latency.

## Build and run

```bash
make
```

```bash
make bench
```

| Command | Does |
| --- | --- |
| `make VARIANT=tickless` | One variant (`make clean` is not needed when switching) |
| `make bench-build` | All five into `bench/TickBench-<variant>.elf` |
| `make bench` | Run them on e200-rs; write `bench/results.json` and `bench/results.md` (every table of RESULTS.md) |
| `make sil-test` | The same runs, checked by pytest (46 checks) |
| `make mypy` | Type-check `tools/` and `tests/` |
| `make flash VARIANT=...` | Program one variant on the board |

CMake builds one variant:
`cmake -B build -DBENCH_VARIANT=tickless && cmake --build build`.

The Python tools use the virtual environment `venv_TickBench`, which the
Makefile creates from `requirements.txt`. The runs need
`e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs), in `PATH` or
named by `E200_SIM`.

## On the board

Flash a variant. With nothing connected, the red LED beats at once (two
quick pulses, then a pause, once a second), and turning the potentiometer
dims and brightens blue. Let it run for at least 11 s, halt the core and
read `bench_diag` (256 bytes, layout in `include/bench.h`; for example
`x/64xw &bench_diag` in GDB). `decode_diag()` in `tools/bench_sil.py`
decodes a dump of it. A logic analyser on PC11, PC12 and PC13 gives the
same pin figures. The work per release (`BENCH_WORK_LOOPS`) and the
window (`BENCH_WINDOW_S`) are defaults in `include/bench.h`.

Test HW: DEVKIT-MPC5744P Rev. E1 (not yet run on a board). Fsys: 160 MHz
PLL from the 40 MHz crystal. Target: flash.
