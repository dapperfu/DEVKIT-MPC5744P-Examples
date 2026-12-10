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
(`src/bench_isr.c`, `src/bench_wait.S`). The QEMU model leaves `wait` on
any pending interrupt even with MSR[EE] = 0, but that is not relied on.

The FreeRTOS kernel itself is not changed. A truly tickless FreeRTOS would
be a fork, because delays and timeouts count ticks throughout `tasks.c`.
`tickless` is as close to one as an unmodified kernel gets.

## Results in QEMU

Every figure, with more tables (periods, pin timing, the smoke test, raw
counters), how they bear on the case for a fully tickless kernel, and a
table for the board results, is in [RESULTS.md](RESULTS.md).

These come from `make bench QEMU_SRC=...`. Each variant runs in the e200
fork's `devkit-mpc5744p` machine for 12.5 s of virtual time, with its
potentiometer at 1229 of 4095. The figures
cover a 10 s window that starts one second after the epoch. QEMU runs in
strict lockstep with `-icount shift=4,sleep=off`, so every instruction
takes 16 ns of virtual time. The images are built with the project's
default flags, which do no optimisation. Absolute times are therefore
several times what the 160 MHz core would take, but the comparisons
between variants hold.

| Variant | Interrupts/s | Tick/s | Handler time | Busy | Host s per virtual s |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 1,000 | 1,000 | 0.74 % | 14.0 % | 0.233 |
| `tick10k` | 10,000 | 10,000 | 2.96 % | 24.0 % | 0.352 |
| `idle1k` | 1,000 | 1,000 | 0.77 % | 14.1 % | 0.225 |
| `timer1k` | 5,000 | 1,000 | 6.24 % | 24.3 % | 0.304 |
| `tickless` | 4,048 | 48 | 5.83 % | 24.6 % | 0.286 |

Release latency against the exact grid, in µs (min / mean / max, with the
standard deviation in brackets):

| Variant | T3000 | T1024 | T128 | T100 |
| --- | --- | --- | --- | --- |
| `tick1k` | 57.9 / 368.7 / 682.1 (253.4) | 110.6 / 585.7 / 1081.2 (287.8) | 141.8 / 591.6 / 1060.6 (285.8) | 121.4 / 127.6 / 177.1 (14.4) |
| `tick10k` | 10.4 / 42.9 / 79.2 (26.5) | 10.3 / 68.3 / 140.0 (32.5) | 41.5 / 97.6 / 161.8 (32.6) | 43.1 / 48.5 / 113.3 (15.8) |
| `idle1k` | 58.2 / 368.9 / 682.4 (253.4) | 110.8 / 585.9 / 1081.7 (287.8) | 142.0 / 591.8 / 1060.9 (285.8) | 121.6 / 127.9 / 177.7 (14.4) |
| `timer1k` | 21.8 / 24.9 / 46.3 (4.5) | 21.7 / 29.6 / 81.3 (15.6) | 57.6 / 69.2 / 108.2 (18.8) | 64.8 / 70.1 / 136.4 (16.5) |
| `tickless` | 22.3 / 34.1 / 59.7 (5.1) | 22.3 / 40.4 / 91.6 (17.4) | 59.5 / 82.8 / 126.0 (22.5) | 74.4 / 79.9 / 148.3 (16.9) |

Missed releases are those later than one period. Pin jitter is measured
from the harness's edge times, outside the firmware: it is the spread
(peak to peak) of each edge's phase against its ideal time, in µs. Blue
is lit for the potentiometer at 1229 of 4095: 3 ms of every 10 ms, 30 %.

| Variant | Missed | T1024 pin | Heartbeat pin | Blue lit |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 21,120 | 969.2 | 55.2 | 29.7 % |
| `tick10k` | 0 | 129.7 | 69.7 | 29.6 % |
| `idle1k` | 21,120 | 969.4 | 55.3 | 29.7 % |
| `timer1k` | 0 | 59.6 | 71.2 | 29.6 % |
| `tickless` | 0 | 69.3 | 73.0 | 29.6 % |

In every variant the red LED beats exactly: pulses of 69.93 to
69.95 ms, a gap of at most 180.07 ms between them, and a
beat period of 1000.000 ms. Every variant makes exactly rate × 10 s
releases per task, and none is ever early. `make sil-test` checks this,
blue's 3 ms in every 10 ms, and the bounds behind the tables.

## What the numbers say

- **Release timing comes from the deadline timer, not from stopping the
  tick.** `timer1k` keeps its 1 kHz tick and has the lowest jitter for
  every task whose rate doesn't fit the tick. Its T3000 latency spread is
  4.5 µs (standard deviation), against 26.5 µs at 10 kHz and 253 µs at
  1 kHz.
- **For a rate that fits the tick, the tick is best.** `T100` has a
  14.4 µs standard deviation at a 1 kHz tick, against 16.5 µs with the
  deadline timer and 15.8 µs at 10 kHz. The heartbeat's edges agree (55 µs
  peak to peak at 1 kHz, 70 to 73 µs otherwise).
- **A low-priority 1 kHz thread is enough for a smoke test.** Below every
  measured task, its worst heartbeat edge is 73 µs off the ideal, far
  below anything the eye could see, and blue's pulses are 3 ms to within
  0.11 ms.
- **A 1 kHz tick cannot time rates that are not multiples of 1 ms.**
  `T3000` releases in bursts of three per tick, up to two thirds of a tick
  late. `T1024` and `T128` drift up to one tick late. In `tick1k`, 21,120
  of the 42,520 releases in the window came more than a period late.
- **A faster tick buys precision with overhead.** `tick10k` misses
  nothing, but 10,000 interrupts per second raise CPU use from 14 % to
  24 %. That is as much as the deadline timer costs, with about six times
  its jitter on `T3000`.
- **The deadline timer is not free.** It takes about 4,000 interrupts per
  second here instead of 1,000 ticks. That raises the time in handlers
  from 0.7 % to 6 % (unoptimised code). The smoke test's 1,000 releases a
  second add no interrupts, because each one falls on a `T3000` release.
- **Tickless idle does nothing for this workload.** In `idle1k` some task
  is always due within one tick, so the kernel never has two idle ticks to
  suppress. Its results match `tick1k`.
- **Stopping the tick costs wake-up latency.** `tickless` takes 95 % fewer
  tick interrupts than `timer1k` (48 per second, against 1,000) and sleeps
  about 3,590 times a second. Every wake-up, though, goes through the
  sleep exit (tick step, timer restart) before the task runs. That adds
  about 9 µs to the mean latency (`T3000`: 34.1 against 24.9 µs) and a
  little jitter. Total CPU use barely changes (24.6 % against 24.3 %).
- **Sleeping made the simulation only a little faster.** QEMU's TCG runs
  the spinning idle loop cheaply, and interrupts cost the most. `tickless`
  simulates 6 % faster than `timer1k` (0.286 against 0.304 host seconds
  per virtual second), but `tick1k` is fastest (0.233).

On the board, interrupts and context switches take far fewer nanoseconds
than at 16 ns per instruction. The latencies shrink, but the ranking
should hold. The board run below is still to be done.

## Build and run

```bash
make
```

```bash
make bench QEMU_SRC=/path/to/qemu-powerpc-e200-eabi
```

| Command | Does |
| --- | --- |
| `make VARIANT=tickless` | One variant (`make clean` is not needed when switching) |
| `make bench-build` | All five into `bench/TickBench-<variant>.elf` |
| `make bench QEMU_SRC=...` | Run them in QEMU; write `bench/results.json` and `bench/results.md` (every table of RESULTS.md) |
| `make sil-test QEMU_SRC=...` | The same runs, checked by pytest (46 checks) |
| `make mypy` | Type-check `tools/` and `tests/` |
| `make flash VARIANT=...` | Program one variant on the board |

CMake builds one variant:
`cmake -B build -DBENCH_VARIANT=tickless && cmake --build build`.

The Python tools use the virtual environment `venv_TickBench`, which the
Makefile creates from `requirements.txt`. QEMU is the e200 fork
(`qemu-system-ppc` on `PATH` or in `/opt/e200-toolchain/bin`, or `QEMU=`).
`QEMU_SRC` is its source tree, for `scripts/e200_sil.py`.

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
