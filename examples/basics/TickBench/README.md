# TickBench

DEVKIT-MPC5744P: does a tickless FreeRTOS kernel time tasks better than a
ticking one? The same five periodic tasks run in five builds that differ
only in how FreeRTOS keeps time. The comparison measures each release
against an exact grid. On the board, the red LED beats like a heart at
1 Hz, driven by a 1 kHz task. Every build uses the unchanged FreeRTOS
V11.2.0 kernel and MPC5744P port of `../Hello_World_FreeRTOS`, with static
allocation only.

## The workload

| Task | Rate | Period | Priority | Pin |
| --- | --- | --- | --- | --- |
| `T3000` | 3000 Hz | 333.333 µs | 7 | blue, PC13: toggles |
| `T1024` | 1024 Hz | 976.5625 µs | 6 | green, PC12: toggles |
| `Heart` | 1000 Hz | 1 ms | 5 | red, PC11: heartbeat at 1 Hz |
| `T128` | 128 Hz | 7.8125 ms | 4 | - |
| `T100` | 100 Hz | 10 ms | 3 | - |

Priorities are rate monotonic. Each release stamps the time from PIT_0
channel 1 (25 ns) and sets its pin. It then does a fixed busy loop
(`BENCH_WORK_LOOPS`, 100 passes). `Heart` and `T100` have periods that are
a whole number of 1 ms ticks; the other three do not. `T3000` is faster
than a 1 kHz tick.

Release n of a task at rate r is due at `epoch + ceil(n × 40 MHz / r)`.
The epoch is tick 0, found from PIT_0 channel 0. Latency is the release
time minus that due time, so it shows a tick's quantisation as well as
scheduling delay.

### The heartbeat

`Heart` runs every millisecond and sets the red LED from its release
number. The pattern is the one Linux's heartbeat LED trigger uses
(`drivers/leds/trigger/ledtrig-heartbeat.c`): two 70 ms pulses, the second
a quarter period after the first, then off for the rest of the period.
With a period of 1 s:

| Time in each beat | Red LED |
| --- | --- |
| 0 to 70 ms | on ("lub") |
| 70 to 250 ms | off |
| 250 to 320 ms | on ("dub") |
| 320 to 1000 ms | off |

Release n is n milliseconds after the epoch, so the LED's level is a
function of n alone (`heart_level()` in `src/bench_tasks.c`). A late or
skipped release cannot shift the beat. The 1 kHz task does real work:
every millisecond it is released, timed and accounted like the others. In
a millisecond where the pattern doesn't change, it writes the same level
again.

`T3000` toggles blue at 1.5 kHz and `T1024` toggles green at 512 Hz. To
the eye they only make the LED dimly blue-green, so the heartbeat shows
clearly in red.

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

Every figure, with more tables (periods, pin timing, heartbeat, raw
counters), how they bear on the case for a fully tickless kernel, and a
table for the board results, is in [RESULTS.md](RESULTS.md).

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
| `tick1k` | 1,000 | 1,000 | 0.74 % | 16.4 % | 0.353 |
| `tick10k` | 10,000 | 10,000 | 2.95 % | 26.4 % | 0.494 |
| `idle1k` | 1,000 | 1,000 | 0.77 % | 16.5 % | 0.365 |
| `timer1k` | 5,000 | 1,000 | 6.24 % | 26.7 % | 0.445 |
| `tickless` | 4,048 | 48 | 5.83 % | 25.6 % | 0.423 |

Release latency against the exact grid, in µs (min / mean / max, with the
standard deviation in brackets):

| Variant | T3000 | T1024 | Heart | T128 | T100 |
| --- | --- | --- | --- | --- | --- |
| `tick1k` | 58.4 / 368.9 / 682.1 (253.2) | 111.4 / 586.4 / 1082.1 (287.8) | 120.3 / 121.5 / 147.4 (3.7) | 174.5 / 624.1 / 1093.2 (285.8) | 153.7 / 160.2 / 210.4 (14.5) |
| `tick10k` | 10.4 / 42.9 / 79.2 (26.5) | 10.3 / 68.4 / 140.3 (32.5) | 41.6 / 45.2 / 77.6 (10.0) | 41.8 / 102.6 / 175.6 (36.1) | 74.8 / 81.0 / 145.8 (16.6) |
| `idle1k` | 58.6 / 369.2 / 682.4 (253.2) | 111.7 / 586.6 / 1082.2 (287.8) | 120.6 / 121.7 / 147.7 (3.7) | 174.8 / 624.4 / 1093.5 (285.8) | 154.0 / 160.4 / 210.7 (14.5) |
| `timer1k` | 21.8 / 24.9 / 46.2 (4.5) | 21.7 / 29.6 / 81.5 (15.6) | 60.8 / 65.5 / 113.7 (12.8) | 57.9 / 73.1 / 137.5 (23.7) | 97.2 / 104.8 / 169.5 (18.7) |
| `tickless` | 22.3 / 34.1 / 59.7 (5.1) | 22.3 / 40.2 / 91.8 (17.7) | 63.7 / 74.6 / 123.5 (13.9) | 68.8 / 89.3 / 158.6 (29.5) | 106.8 / 114.6 / 181.3 (19.1) |

Missed releases are those later than one period. Pin jitter is measured
from the harness's edge times, outside the firmware: it is the spread
(peak to peak) of each edge's phase against its ideal time, in µs.

| Variant | Missed | T3000 pin | T1024 pin | Heartbeat pin |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 21,120 | 623.7 | 969.3 | 24.9 |
| `tick10k` | 0 | 68.8 | 129.9 | 33.7 |
| `idle1k` | 21,120 | 623.7 | 969.2 | 25.1 |
| `timer1k` | 0 | 24.5 | 59.8 | 39.8 |
| `tickless` | 0 | 37.4 | 69.5 | 41.8 |

In every variant the red LED beats exactly: pulses of 69.96 to 69.98 ms,
a 180.02 to 180.04 ms gap between them, and a beat period of
1000.000 ms. Every variant makes exactly rate × 10 s releases per task,
and none is ever early. `make sil-test` checks this and the bounds behind
the tables.

## What the numbers say

- **Release timing comes from the deadline timer, not from stopping the
  tick.** `timer1k` keeps its 1 kHz tick and has the lowest jitter for
  every task whose rate doesn't fit the tick. Its T3000 latency spread is
  4.5 µs (standard deviation), against 26.5 µs at 10 kHz and 253 µs at
  1 kHz.
- **For a rate that fits the tick, the tick is best.** `Heart` (1 kHz) has
  a 3.7 µs standard deviation at a 1 kHz tick, against 12.8 µs with the
  deadline timer. On the timer, `Heart` shares every third `T3000` release
  and waits behind it. The heartbeat pattern is exact in all five
  variants: its worst edge error is 42 µs, far below anything the eye
  could see.
- **A 1 kHz tick cannot time rates that are not multiples of 1 ms.**
  `T3000` releases in bursts of three per tick, up to two thirds of a tick
  late. `T1024` and `T128` drift up to one tick late. In `tick1k`, 21,120
  of the 52,520 releases in the window came more than a period late.
- **A faster tick buys precision with overhead.** `tick10k` misses
  nothing, but 10,000 interrupts per second raise CPU use from 16 % to
  26 %. That is as much as the deadline timer costs, with about six times
  its jitter on `T3000`.
- **The deadline timer is not free.** It takes about 4,000 interrupts per
  second here instead of 1,000 ticks. That raises the time in handlers
  from 0.7 % to 6 % (unoptimised code). The 1,000 `Heart` releases add no
  interrupts, because each one falls on a `T3000` release.
- **Tickless idle does nothing for this workload.** In `idle1k` some task
  is always due within one tick, so the kernel never has two idle ticks to
  suppress. Its results match `tick1k`.
- **Stopping the tick costs wake-up latency.** `tickless` takes 95 % fewer
  tick interrupts than `timer1k` (48 per second, against 1,000) and sleeps
  about 3,560 times a second. Every wake-up, though, goes through the
  sleep exit (tick step, timer restart) before the task runs. That adds
  about 9 µs to the mean latency (`T3000`: 34.1 against 24.9 µs) and a
  little jitter. Total CPU use barely changes (25.6 % against 26.7 %).
- **Sleeping made the simulation only a little faster.** QEMU's TCG runs
  the spinning idle loop cheaply, and interrupts cost the most. `tickless`
  simulates 5 % faster than `timer1k` (0.423 against 0.445 host seconds
  per virtual second), but `tick1k` is fastest (0.353).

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
| `make sil-test QEMU_SRC=...` | The same runs, checked by pytest (41 checks) |
| `make mypy` | Type-check `tools/` and `tests/` |
| `make flash VARIANT=...` | Program one variant on the board |

CMake builds one variant:
`cmake -B build -DBENCH_VARIANT=tickless && cmake --build build`.

The Python tools use the virtual environment `venv_TickBench`, which the
Makefile creates from `requirements.txt`. QEMU is the e200 fork
(`qemu-system-ppc` on `PATH` or in `/opt/e200-toolchain/bin`, or `QEMU=`).
`QEMU_SRC` is its source tree, for `scripts/e200_sil.py`.

## On the board

Flash a variant. The red LED beats at once: two quick pulses, then a
pause, once a second. Let it run for at least 11 s, halt the core and read
`bench_diag` (296 bytes, layout in `include/bench.h`; for example
`x/74xw &bench_diag` in GDB). `decode_diag()` in `tools/bench_sil.py`
decodes a dump of it. A logic analyser on PC11, PC12 and PC13 gives the
same pin figures. The work per release (`BENCH_WORK_LOOPS`) and the
window (`BENCH_WINDOW_S`) are defaults in `include/bench.h`.

Test HW: DEVKIT-MPC5744P Rev. E1 (not yet run on a board). Fsys: 160 MHz
PLL from the 40 MHz crystal. Target: flash.
