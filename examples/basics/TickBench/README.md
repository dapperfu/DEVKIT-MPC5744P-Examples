# TickBench

DEVKIT-MPC5744P: does a tickless FreeRTOS kernel time tasks better than a
ticking one? The same four periodic tasks run in five builds that differ
only in how FreeRTOS keeps time. The comparison measures each release
against an exact grid. Every build uses the unchanged FreeRTOS V11.2.0
kernel and MPC5744P port of `../Hello_World_FreeRTOS`, with static
allocation only.

## The workload

| Task | Rate | Period | Priority | Pin |
| --- | --- | --- | --- | --- |
| `T3000` | 3000 Hz | 333.333 µs | 6 | blue, PC13 |
| `T1024` | 1024 Hz | 976.5625 µs | 5 | green, PC12 |
| `T128` | 128 Hz | 7.8125 ms | 4 | red, PC11 |
| `T100` | 100 Hz | 10 ms | 3 | - |

Each release stamps the time from PIT_0 channel 1 (25 ns) and toggles its
pin. It then does a fixed busy loop (`BENCH_WORK_LOOPS`, 100 passes). Only
`T100` has a period that is a whole number of 1 ms ticks. `T3000` is faster
than a 1 kHz tick.

Release n of a task at rate r is due at `epoch + ceil(n × 40 MHz / r)`.
The epoch is tick 0, found from PIT_0 channel 0. Latency is the release
time minus that due time, so it shows a tick's quantisation as well as
scheduling delay.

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

Every figure, with more tables (periods, pin timing, raw counters), how
they bear on the case for a fully tickless kernel, and a table for the
board results, is in [RESULTS.md](RESULTS.md).

These come from `make bench QEMU_SRC=...`. Each variant runs in the e200
fork's `devkit-mpc5744p` machine for 12.5 s of virtual time. The figures
cover a 10 s window that starts one second after the epoch. QEMU runs in
strict lockstep with `-icount shift=4,sleep=off`, so every instruction
takes 16 ns of virtual time. The images are built with the project's
default flags, which do no optimisation. Absolute times are therefore
several times what the 160 MHz core would take, but the comparisons
between variants hold.

| Variant | Interrupts/s | Tick/s | Handler time | Busy | Host s per virtual s |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 1000 | 1000 | 0.59 % | 13.0 % | 0.359 |
| `tick10k` | 10000 | 10000 | 2.80 % | 23.0 % | 0.500 |
| `idle1k` | 1000 | 1000 | 0.62 % | 13.1 % | 0.347 |
| `timer1k` | 5000 | 1000 | 5.43 % | 22.6 % | 0.450 |
| `tickless` | 4048 | 48 | 5.08 % | 22.3 % | 0.450 |

Release latency against the exact grid, in µs (min / mean / max, with the
standard deviation in brackets):

| Variant | T3000 | T1024 | T128 | T100 |
| --- | --- | --- | --- | --- |
| `tick1k` | 56.5 / 367.2 / 680.6 (253.3) | 109.2 / 584.4 / 1080.1 (287.8) | 140.4 / 590.3 / 1059.6 (285.8) | 120.1 / 126.3 / 176.1 (14.5) |
| `tick10k` | 8.8 / 42.4 / 79.2 (27.2) | 10.4 / 68.1 / 140.0 (32.4) | 41.3 / 97.3 / 161.8 (32.6) | 41.7 / 47.1 / 112.8 (15.8) |
| `idle1k` | 56.8 / 367.5 / 680.9 (253.3) | 109.5 / 584.7 / 1080.3 (287.8) | 140.7 / 590.6 / 1059.9 (285.8) | 120.3 / 126.6 / 176.1 (14.5) |
| `timer1k` | 20.8 / 22.4 / 40.1 (2.9) | 20.7 / 28.0 / 75.2 (14.8) | 56.5 / 67.2 / 105.7 (18.3) | 59.9 / 65.1 / 131.6 (16.4) |
| `tickless` | 21.3 / 31.3 / 53.4 (3.7) | 21.4 / 38.7 / 85.5 (16.4) | 57.3 / 81.0 / 122.5 (21.7) | 68.4 / 73.9 / 142.4 (16.8) |

Missed releases are those later than one period. Pin jitter is measured
from the harness's edge times, outside the firmware: it is the spread
(peak to peak) of each edge's phase against the first edge, in µs.

| Variant | Missed | T3000 pin | T1024 pin | T128 pin |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 21120 | 624.0 | 969.4 | 916.6 |
| `tick10k` | 0 | 70.4 | 129.7 | 120.5 |
| `idle1k` | 21120 | 624.0 | 969.3 | 916.6 |
| `timer1k` | 0 | 19.4 | 54.5 | 49.2 |
| `tickless` | 0 | 32.1 | 64.0 | 65.2 |

Every variant makes exactly rate × 10 s releases per task, and none is
ever early. `make sil-test` checks this and the bounds behind the tables.

## What the numbers say

- **Release timing comes from the deadline timer, not from stopping the
  tick.** `timer1k` keeps its 1 kHz tick and has the lowest jitter of all
  five. Its T3000 spread is 3 µs (standard deviation), against 27 µs at
  10 kHz and 253 µs at 1 kHz.
- **A 1 kHz tick cannot time rates that are not multiples of 1 ms.**
  `T3000` releases in bursts of three per tick, up to two thirds of a tick
  late. `T1024` and `T128` drift up to one tick late. In `tick1k`, 21,120
  of the 42,520 releases in the window came more than a period late.
- **A faster tick buys precision with overhead.** `tick10k` misses
  nothing, but 10,000 interrupts per second raise CPU use from 13 % to
  23 %. That is as much as the deadline timer costs, with ten times its
  jitter.
- **The deadline timer is not free.** It takes one interrupt per release,
  about 4,000 per second here instead of 1,000 ticks. That raises the time
  in handlers from 0.6 % to 5 % (unoptimised code). Many interrupts at
  unrelated times are the price of exact release times.
- **Tickless idle does nothing for this workload.** In `idle1k` some task
  is always due within one tick, so the kernel never has two idle ticks to
  suppress. Its results match `tick1k`.
- **Stopping the tick costs wake-up latency.** `tickless` takes 95 % fewer
  tick interrupts than `timer1k` (48 per second, against 1,000) and sleeps
  about 3,600 times a second. Every wake-up, though, goes through the
  sleep exit (tick step, timer restart) before the task runs. That adds
  about 9 µs to the mean latency and a little jitter. Total CPU use is
  unchanged, because the release interrupts dominate.
- **Sleeping did not make the simulation faster here.** QEMU's TCG runs
  the spinning idle loop cheaply, and interrupts cost the most. `tick1k`
  simulates fastest (0.36 host seconds per virtual second), and `tickless`
  is no faster than `timer1k`. The QEMU speed-up from sleeping needs long
  idle gaps, which this workload does not have.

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
| `make bench QEMU_SRC=...` | Run them in QEMU; write `bench/results.json` and `bench/results.md` |
| `make sil-test QEMU_SRC=...` | The same runs, checked by pytest (36 checks) |
| `make mypy` | Type-check `tools/` and `tests/` |
| `make flash VARIANT=...` | Program one variant on the board |

CMake builds one variant:
`cmake -B build -DBENCH_VARIANT=tickless && cmake --build build`.

The Python tools use the virtual environment `venv_TickBench`, which the
Makefile creates from `requirements.txt`. QEMU is the e200 fork
(`qemu-system-ppc` on `PATH` or in `/opt/e200-toolchain/bin`, or `QEMU=`).
`QEMU_SRC` is its source tree, for `scripts/e200_sil.py`.

## On the board

Flash a variant, let it run for at least 11 s, halt the core and read
`bench_diag` (256 bytes, layout in `include/bench.h`; for example
`x/64xw &bench_diag` in GDB). `decode_diag()` in `tools/bench_sil.py`
decodes a dump of it. A logic analyser on PC11, PC12 and PC13 gives the
same pin jitter figures. The work per release (`BENCH_WORK_LOOPS`) and
the window (`BENCH_WINDOW_S`) are defaults in `include/bench.h`.

Test HW: DEVKIT-MPC5744P Rev. E1 (not yet run on a board). Fsys: 160 MHz
PLL from the 40 MHz crystal. Target: flash.
