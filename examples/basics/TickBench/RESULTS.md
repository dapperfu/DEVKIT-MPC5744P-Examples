# TickBench results

Does a tickless FreeRTOS kernel time periodic tasks better than a ticking
one on the MPC5744P? These are the measurements from the five TickBench
variants on the emulator e200-rs, with what they mean for the claims commonly made for a
fully tickless kernel. [README.md](README.md) describes how the benchmark
works.

A board smoke test runs beside the measured workload in every variant: a
thread of its own, at the lowest priority, that beats the red LED like a
heart at 1 Hz and sets the blue LED's brightness from the potentiometer.
It is not one of the measured tasks; its LEDs are checked from outside.

**Status:** measured on e200-rs only. The board run is still open (see
[On the board](#on-the-board)).

## Contents

1. [Set-up](#set-up)
2. [Summary](#summary)
3. [Interrupts, CPU and simulation speed](#interrupts-cpu-and-simulation-speed)
4. [Release latency](#release-latency)
5. [Release periods](#release-periods)
6. [Missed releases](#missed-releases)
7. [Pin timing](#pin-timing)
8. [The smoke test: heartbeat and potentiometer](#the-smoke-test-heartbeat-and-potentiometer)
9. [Raw counters](#raw-counters)
10. [Findings](#findings)
11. [The claims for a fully tickless kernel](#the-claims-for-a-fully-tickless-kernel)
12. [Related measurement: Heartbeat](#related-measurement-heartbeat)
13. [Limits of these results](#limits-of-these-results)
14. [On the board](#on-the-board)
15. [Reproducing](#reproducing)

## Set-up

| Item | Value |
| --- | --- |
| Target | DEVKIT-MPC5744P on e200-rs (`e200-sim` 0.1.2) |
| Kernel | FreeRTOS V11.2.0 and the MPC5744P port of `Hello_World_FreeRTOS`, unchanged |
| Allocation | static only, no heap |
| Compiler | LLVM (`/opt/e200-toolchain`), project default flags: no optimisation |
| Timing of the emulator | instruction-timed, strict, in virtual time |
| Run length | 12.5 s of virtual time per variant |
| Measurement window | 10 s, from 1 s after the epoch (tick 0) |
| Pin window | 9.9 s (from 1.05 s to 10.95 s of virtual time) |
| Time stamps | PIT_0 channel 1, 40 MHz (25 ns) |
| Deadline timer | PIT_0 channel 2, one-shot |
| Tick | PIT_0 channel 0 |
| Work per release | 100 passes of a busy loop |
| Potentiometer | RV1 at 1229 of 4095 |

### Workload

| Task | Rate | Period | Priority | Pin | Releases in 10 s |
| --- | ---: | ---: | ---: | --- | ---: |
| `T3000` | 3000 Hz | 333.333 µs | 6 | - | 30,000 |
| `T1024` | 1024 Hz | 976.5625 µs | 5 | green, PC12, toggles | 10,240 |
| `T128` | 128 Hz | 7.8125 ms | 4 | - | 1,280 |
| `T100` | 100 Hz | 10 ms | 3 | - | 1,000 |
| **Total** | | | | | **42,520** |

Release n of a task at rate r is due at `epoch + ceil(n × 40 MHz / r)`
PIT counts. **Latency** is the release time minus that due time. It
includes the rounding to a tick as well as scheduling delay.

### The smoke test

`Heart` (`src/bench_heart.c`) is a fifth thread, in addition to the
workload. It runs at priority 1, below every measured task, and records
nothing in `bench_diag`. It is released 1000 times a second the way the
variant releases the workload (`xTaskDelayUntil`, or the deadline timer),
and sets two LEDs from its release number n (n ms after the epoch):

- **Red, PC11:** the pattern of Linux's heartbeat LED trigger
  (`drivers/leds/trigger/ledtrig-heartbeat.c`) with a 1 s period.
- **Blue, PC13:** every 10 ms it reads ADC_1 channel 6 (the potentiometer
  RV1 on PE12) and lights blue for round(result × 10 / 4095) ms of the
  next 10 ms. With the pot at 1229 that is 3 ms of every 10 ms.

| Red edge | Ideal time in the beat | Level |
| --- | ---: | --- |
| "lub" starts | 0 ms | on |
| "lub" ends | 70 ms | off |
| "dub" starts | 250 ms | on |
| "dub" ends | 320 ms | off |
| next beat | 1000 ms | on |

With nothing connected to the board, a beating red LED shows that the
program runs, and blue following the pot shows that its I/O works.

### Variants

| Variant | Tick | Tasks released by | Idle task |
| --- | --- | --- | --- |
| `tick1k` | 1 kHz | `xTaskDelayUntil`, ceil(n × 1000 / r) ticks | spins |
| `tick10k` | 10 kHz | `xTaskDelayUntil`, ceil(n × 10000 / r) ticks | spins |
| `idle1k` | 1 kHz | as `tick1k` | FreeRTOS tickless idle, `wait` |
| `timer1k` | 1 kHz | deadline timer, task notification | spins |
| `tickless` | 1 kHz, stopped while idle | deadline timer, task notification | tickless idle, `wait` |

## Summary

| Variant | Interrupts/s | Busy | T3000 latency, mean / max | T1024 pin jitter (p2p) | Heartbeat edge jitter (p2p) | Missed releases |
| --- | ---: | ---: | --- | ---: | ---: | ---: |
| `tick1k` | 1,000 | 24.0 % | 393.1 / 692.9 µs | 969.9 µs | 94.2 µs | 21,760 |
| `tick10k` | 10,000 | 41.8 % | 50.2 / 88.2 µs | 152.9 µs | 119.2 µs | 0 |
| `idle1k` | 1,000 | 24.3 % | 394.5 / 694.2 µs | 969.6 µs | 93.8 µs | 21,760 |
| `timer1k` | 4,976 | 41.8 % | 43.9 / 86.5 µs | 109.7 µs | 122.1 µs | 0 |
| `tickless` | 4,072 | 37.8 % | 61.1 / 107.0 µs | 131.8 µs | 124.9 µs | 0 |

- **Best timing for rates that don't fit the tick:** `timer1k`, which keeps
  its 1 kHz tick and releases tasks from a hardware deadline timer.
- **Best timing for a rate that fits the tick** (`T100`, and the 1 kHz
  smoke test): the plain 1 kHz tick (`tick1k`).
- **Fewest tick interrupts:** `tickless`, with 88 per second. It times a
  little worse than `timer1k`, and the CPU is busy for 4 points less.
- **Cheapest:** `tick1k`, but it cannot time `T3000` or `T1024`. `idle1k`
  behaves the same, because with this workload it never sleeps.
- **The smoke test works in every variant**, from the lowest priority.

## Interrupts, CPU and simulation speed

| Variant | Interrupts/s | Tick/s | Deadline timer/s | Time in handlers | Idle | Busy | Sleeps/s | Host s for the run | Host s per virtual s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 1,000 | 1,000 | 0 | 1.24 % | 76.0 % | 24.0 % | 0 | 37.51 | 3.001 |
| `tick10k` | 10,000 | 10,000 | 0 | 5.24 % | 58.2 % | 41.8 % | 0 | 41.51 | 3.321 |
| `idle1k` | 1,000 | 1,000 | 0 | 1.34 % | 75.7 % | 24.3 % | 0 | 37.40 | 2.992 |
| `timer1k` | 4,976 | 1,000 | 3,976 | 10.58 % | 58.2 % | 41.8 % | 0 | 40.17 | 3.214 |
| `tickless` | 4,072 | 88 | 3,984 | 10.15 % | 62.2 % | 37.8 % | 3,248 | 24.68 | 1.974 |

- **Interrupts** are counted in the window. One deadline-timer interrupt
  handles every release that is due by the time its handler runs, so there
  are fewer interrupts than the 5,252 releases per second (4,252 of the
  workload, 1,000 of the smoke test).
- **Time in handlers** runs from a handler's entry to its exit. It leaves
  out the port's entry and exit code and any task switch, so it is a lower
  bound on what an interrupt costs.
- **Idle** is the idle task looping (each pass no longer than twice the
  shortest), plus the time in `wait` less the handlers that ran during it.
  **Busy** is 100 % minus idle, and includes the smoke test.
- **Host time** is the wall-clock time to simulate the 12.5 s run, one
  variant after the other (`TB_JOBS=1`), on a computer that had other work too.

## Release latency

Release time minus due time on the exact grid, in µs. No release in any
variant was early: every minimum is above zero.

### Minimum / mean / maximum

| Variant | T3000 | T1024 | T128 | T100 |
| --- | --- | --- | --- | --- |
| `tick1k` | 97.7 / 393.1 / 692.9 | 173.7 / 648.0 / 1143.6 | 240.5 / 677.5 / 1146.8 | 206.2 / 216.9 / 301.0 |
| `tick10k` | 18.0 / 50.2 / 88.2 | 17.1 / 82.3 / 170.0 | 71.4 / 139.6 / 223.9 | 74.0 / 84.1 / 194.0 |
| `idle1k` | 99.3 / 394.5 / 694.2 | 175.3 / 649.6 / 1144.9 | 243.1 / 679.0 / 1148.5 | 207.8 / 218.4 / 302.4 |
| `timer1k` | 37.8 / 43.9 / 86.5 | 37.5 / 59.9 / 147.2 | 99.2 / 135.8 / 201.8 | 112.2 / 126.4 / 234.7 |
| `tickless` | 39.2 / 61.1 / 107.0 | 39.2 / 81.7 / 171.0 | 103.5 / 159.6 / 223.7 | 129.6 / 148.0 / 255.5 |

### Standard deviation

| Variant | T3000 | T1024 | T128 | T100 |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 240.7 | 287.2 | 284.4 | 24.5 |
| `tick10k` | 26.1 | 38.6 | 42.4 | 28.3 |
| `idle1k` | 240.5 | 287.2 | 284.3 | 24.6 |
| `timer1k` | 8.9 | 32.3 | 38.7 | 32.5 |
| `tickless` | 10.8 | 36.9 | 42.3 | 36.0 |

### Spread (maximum minus minimum)

| Variant | T3000 | T1024 | T128 | T100 |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 595.2 | 969.9 | 906.3 | 94.8 |
| `tick10k` | 70.3 | 153.0 | 152.5 | 120.0 |
| `idle1k` | 594.9 | 969.6 | 905.4 | 94.6 |
| `timer1k` | 48.7 | 109.7 | 102.5 | 122.6 |
| `tickless` | 67.8 | 131.8 | 120.3 | 125.9 |

`T100` is the task whose period is a whole number of 1 ms ticks. At a
1 kHz tick it is the only task timed well, and it is timed best there. Its
release shares a tick or an interrupt with releases of every faster task
and runs after them.

## Release periods

Time from one release of a task to the next, in µs (minimum / maximum).

| Variant | T3000 (333.3) | T1024 (976.6) | T128 (7812.5) | T100 (10000.0) |
| --- | --- | --- | --- | --- |
| `tick1k` | 36.1 / 928.5 | 36.6 / 1005.2 | 6997.0 / 8003.5 | 9905.3 / 10096.5 |
| `tick10k` | 293.9 / 403.5 | 839.8 / 1003.5 | 7732.8 / 7965.0 | 9880.1 / 10122.5 |
| `idle1k` | 36.3 / 928.2 | 36.7 / 1005.5 | 6996.4 / 8003.1 | 9905.4 / 10097.7 |
| `timer1k` | 284.7 / 382.0 | 874.0 / 1013.4 | 7714.7 / 7915.1 | 9877.5 / 10125.8 |
| `tickless` | 282.6 / 384.1 | 870.6 / 1011.6 | 7707.9 / 7925.6 | 9874.1 / 10129.5 |

At 1 kHz, `T3000` runs in bursts: three releases come back to back in the
same tick (36 µs apart, the time one release takes), then nothing until
the next tick. `T1024` and `T128` alternate between a whole number of ticks
below and above their period.

## Missed releases

A release is missed when it comes more than one period after its due time,
or when the deadline timer has to skip it.

| Variant | T3000 | T1024 | T128 | T100 | Total |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 20,000 | 1,760 | 0 | 0 | 21,760 |
| `tick10k` | 0 | 0 | 0 | 0 | 0 |
| `idle1k` | 20,000 | 1,760 | 0 | 0 | 21,760 |
| `timer1k` | 0 | 0 | 0 | 0 | 0 |
| `tickless` | 0 | 0 | 0 | 0 | 0 |

At 1 kHz, two of every three `T3000` releases come a third or two thirds of
a tick after they are due, which is more than its 333 µs period. Every
variant still makes exactly the right number of releases: rate × 10 s for
each task. So the average rate is exact everywhere; only the timing within
it differs.

## Pin timing

The emulator reports every change of the RGB LED with its virtual time,
which measures from outside the firmware. Green toggles at every release of
`T1024`. Each edge's phase is taken against the first edge plus n periods,
over the 9.9 s pin window, in µs. The spread agrees with that of the
firmware's own `T1024` latency.

| Variant | T1024 p2p | T1024 std | T1024 edges |
| --- | ---: | ---: | ---: |
| `tick1k` | 969.9 | 287.1 | 10,137 |
| `tick10k` | 152.9 | 38.6 | 10,138 |
| `idle1k` | 969.6 | 287.1 | 10,137 |
| `timer1k` | 109.7 | 33.3 | 10,138 |
| `tickless` | 131.8 | 38.2 | 10,138 |

## The smoke test: heartbeat and potentiometer

### Red: the heartbeat

Whole beats in the pin window, whether the edges follow on/off/on/off, the
measured widths (ms, minimum / maximum, with the ideal in brackets), and
each edge's phase against the ideal pattern.

| Variant | Beats | Pattern | Lub ms (70) | Gap ms (180) | Dub ms (70) | Beat ms (1000) | Edge phase p2p µs | Edge phase std µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 9 | yes | 69.906 / 69.907 | 180.093 / 180.094 | 69.906 / 69.907 | 999.999 / 1000.001 | 94.2 | 46.7 |
| `tick10k` | 9 | yes | 69.881 / 69.882 | 180.118 / 180.119 | 69.881 / 69.881 | 1000.000 / 1000.001 | 119.2 | 59.3 |
| `idle1k` | 9 | yes | 69.906 / 69.908 | 180.093 / 180.094 | 69.907 / 69.907 | 999.999 / 1000.000 | 93.8 | 46.6 |
| `timer1k` | 9 | yes | 69.878 / 69.879 | 180.121 / 180.122 | 69.878 / 69.879 | 1000.000 / 1000.000 | 122.1 | 60.7 |
| `tickless` | 9 | yes | 69.875 / 69.875 | 180.125 / 180.125 | 69.875 / 69.875 | 1000.000 / 1000.000 | 124.9 | 62.4 |

The beat period is exact in every variant. The pulses are 93 to 125 µs short
of 70 ms: the `on` edges at 0 and 250 ms share their release with `T1024` and
`T128`, which run first, and the `off` edges share less.

### Blue: the potentiometer

The potentiometer is at 1229 of 4095, so blue should be lit 3 ms of every
10 ms (30 %).

| Variant | Lit | Pulse ms min / max | Period ms min / max | Edges |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 29.40 % | 2.849 / 3.000 | 9.905 / 10.094 | 1,980 |
| `tick10k` | 29.27 % | 2.876 / 2.959 | 9.880 / 10.120 | 1,980 |
| `idle1k` | 29.40 % | 2.849 / 3.000 | 9.905 / 10.094 | 1,980 |
| `timer1k` | 29.30 % | 2.836 / 2.940 | 9.877 / 10.122 | 1,980 |
| `tickless` | 29.28 % | 2.836 / 2.940 | 9.875 / 10.125 | 1,980 |

Blue is lit a little less than 30 %, because its `on` edges share their release
with `T100` and every thirtieth `T3000`, and its `off` edges share less.

## Raw counters

`bench_diag` at the end of each run. Counts are PIT counts (25 ns) summed
over the 10 s window, which is 400,000,000 counts long. The epoch is in
PIT counts since the time stamp timer started.

| Variant | Epoch | Idle hook calls | Idle spinning | Idle in wait | In handlers |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 7,479 | 1,356,720 | 303,939,497 | 0 | 4,940,480 |
| `tick10k` | 7,479 | 1,129,524 | 232,826,720 | 0 | 20,966,952 |
| `idle1k` | 7,491 | 1,093,139 | 302,925,669 | 0 | 5,375,972 |
| `timer1k` | 7,760 | 1,066,805 | 232,870,026 | 0 | 42,335,478 |
| `tickless` | 7,800 | 32,640 | 37,390,154 | 211,565,002 | 40,580,849 |

## Findings

1. **The deadline timer, not stopping the tick, is what times releases
   precisely.** `timer1k` keeps its 1 kHz tick and has the lowest jitter
   for every rate that does not fit the tick: `T3000` has a standard
   deviation of 8.9 µs, against 26.1 µs at 10 kHz and 241 µs at 1 kHz.
2. **For a rate that fits the tick, the tick is best.** `T100` has a
   standard deviation of 24.5 µs at a 1 kHz tick, against 32.5 µs with the
   deadline timer and 28.3 µs at 10 kHz. The heartbeat's edges agree.
3. **A low-priority 1 kHz thread is enough for a smoke test.** Its worst
   edge is 125 µs off the ideal, and blue's pulses are 3 ms to within 0.17 ms.
4. **A 1 kHz tick cannot time rates that are not multiples of 1 ms.** In
   `tick1k`, 21,760 of the 42,520 releases (51.2 %) came more than a period
   late.
5. **A faster tick buys precision with overhead.** `tick10k` misses
   nothing, but raises CPU use from 24.0 % to 41.8 %. That is as much as the
   deadline timer costs, with about three times its jitter on `T3000`.
6. **The deadline timer is not free.** It takes about 4,000 interrupts per
   second. Time in handlers goes from 1.2 % to 10.6 % with unoptimised code.
7. **Tickless idle does nothing for this workload.** In `idle1k` some task
   is always due within one tick, so the kernel never has the two idle
   ticks it needs before it sleeps. Its results match `tick1k`.
8. **Stopping the tick costs wake-up latency.** `tickless` takes 91 % fewer
   tick interrupts than `timer1k` (88 per second, against 1,000) and
   sleeps 3,248 times a second. Every wake-up goes through the sleep exit
   before the task runs, which adds about 17 µs to the mean latency
   (`T3000`: 61.1 against 43.9 µs). CPU use is 37.8 % against 41.8 %.
9. **Sleeping makes the simulation faster.** e200-rs skips the time in
   `wait`, and has to execute a spinning idle loop. `tickless` took 1.97 host
   seconds per virtual second, `timer1k` 3.21 and `tick1k` 3.00.

## The claims for a fully tickless kernel

How this benchmark bears on the usual arguments for a fully tickless
FreeRTOS on the MPC5744P.

| Claim | What TickBench shows |
| --- | --- |
| Removing the periodic tick makes timing more deterministic | The deadline timer gives the determinism, and works with the tick running (`timer1k`). Stopping the tick then added about 17 µs of mean latency and some jitter (`tickless`). For a tick-aligned rate such as `T100`, the plain tick timed best. |
| Recovered CPU bandwidth | The 1 kHz tick costs about 1.2 % in handlers. Hardware-timed releases cost more (11 %), because releases get their own interrupts. CPU use rose from 24 % to 42 %, or 38 % without the tick. |
| Arbitrary task rates | Confirmed: 128, 1024 and 3000 Hz run with no missed release and microsecond jitter. That comes from the deadline timer, which a ticking kernel can use as well. |
| Tickless idle saves interrupts | Only when tasks leave two whole ticks idle. With tasks at or above the tick rate, standard tickless idle never sleeps (`idle1k`). |
| Faster SIL simulation | Yes: `tickless` took 39 % less host time than `timer1k`, because the emulator skips the time the core waits. |
| "80,000-fold" timing resolution (1 ms tick against a 12.5 ns timer) | That is what the timer can count, not how precisely tasks run. The measured release spread is microseconds to tens of microseconds, set by interrupt and switch latency and by priorities. |

Corrections to points often made in that argument:

- **1,024 Hz on an 80 MHz timer** is exact (78,125 counts), not rounded. On
  the 40 MHz PIT used here it is 39,062.5 counts, so the grid alternates
  39,062 and 39,063 and never drifts.
- **STM_0 is a 32-bit counter.** At 80 MHz it wraps every 53.7 s, so a
  64-bit monotonic clock needs a software extension. TickBench extends
  PIT_0 channel 1, which wraps every 107 s, and makes sure no sleep lasts
  longer than one second.
- **Mainline FreeRTOS has no fully tickless mode.** The kernel counts time
  in ticks throughout, so a fully tickless kernel is a fork that has to be
  maintained and verified. FreeRTOS is not ISO 26262 qualified in any case;
  SAFERTOS is.

## Related measurement: Heartbeat

The Heartbeat example (`../Heartbeat`) runs eight tasks whose periods are
all whole milliseconds, at a 1 kHz tick, on the same emulator. Over 60 s:

| Task | Period | Period spread (p2p) | Worst phase error |
| --- | ---: | ---: | ---: |
| `HeartbeatU32Task` | 10 ms | 29.8 µs | -15.0 µs |
| `HeartbeatU16Task` | 100 ms | 24.6 µs | -10.0 µs |
| `LedRedTask` | 500 ms | 39.0 µs | -34.1 µs |
| `LedGreenTask` | 250 ms | 224.9 µs | -105.4 µs |
| `LedBlueTask` | 125 ms | 460.9 µs | -177.8 µs |

The tick does not round any of those periods. The largest jitter, about
231 µs for blue, comes from the order in which tasks released on the same
tick run, not from the tick interrupt. A tickless kernel would release
those tasks at the same instants, so they would compete in the same way.
TickBench's `T100` shows the same thing: at a rate that fits the tick, the
tick times it best.

## Limits of these results

- **An emulator, not silicon.** In [Benchmark](../../applications/Benchmark_MPC5744P/BENCHMARK_RESULTS.md),
  e200-rs needs 1.2 to 2.7 times as long as the board for the same `-O2`
  loops, so the board should show lower latencies and CPU percentages. The
  code is unoptimised as well. The ranking between variants is the result.
- **One workload.** A workload with long idle gaps (rates well below the
  tick) would let `idle1k` and `tickless` sleep longer, and save more.
- **The smoke test is in every variant.** Its 1 kHz releases are part of
  the interrupts, the time in handlers and the busy figure, and, being
  released on the tick or the deadline timer like the workload, it keeps
  `tickless` from sleeping longer than 1 ms.
- **Handler time is a lower bound**: it leaves out the port's interrupt
  entry and exit and the task switch.
- **The ADC of the emulator** returns the pot setting at once and exactly; on the
  board the reading is noisy, so blue may flicker by 1 ms of duty at the
  edge of a step.

## On the board

Not yet run. For each variant:

1. `make flash VARIANT=<variant>`. With nothing connected, the red LED
   should beat at once (two quick pulses, then a pause, once a second),
   and turning the potentiometer should dim and brighten blue.
2. Run for at least 11 s, halt the core, and dump `bench_diag` (256 bytes,
   for example `x/64xw &bench_diag` in GDB).
3. Decode the dump with `decode_diag()` in `tools/bench_sil.py`.
4. Record PC11, PC12 and PC13 with a logic analyser at 1 MHz or faster for
   the pin timing, the heartbeat pattern and blue's duty.

| Variant | Interrupts/s | Busy | T3000 latency mean / max | T1024 pin p2p | Heartbeat lub / gap / dub ms | Missed | Date, board, commit |
| --- | ---: | ---: | --- | ---: | --- | ---: | --- |
| `tick1k` | | | | | | | |
| `tick10k` | | | | | | | |
| `idle1k` | | | | | | | |
| `timer1k` | | | | | | | |
| `tickless` | | | | | | | |

## Reproducing

From `examples/basics/TickBench`:

```bash
make bench
```

That builds the five variants into `bench/`, runs each on e200-rs and writes
`bench/results.json` and `bench/results.md`. `results.md` holds every
table of this document's sections 3 to 9. Time is virtual, so the
same build gives the same figures; the host times vary with the machine.

```bash
make sil-test
```

runs the 46 checks behind these figures.
