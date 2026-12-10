# TickBench results

Does a tickless FreeRTOS kernel time periodic tasks better than a ticking
one on the MPC5744P? These are the measurements from the five TickBench
variants in QEMU, with what they mean for the claims commonly made for a
fully tickless kernel. [README.md](README.md) describes how the benchmark
works.

A board smoke test runs beside the measured workload in every variant: a
thread of its own, at the lowest priority, that beats the red LED like a
heart at 1 Hz and sets the blue LED's brightness from the potentiometer.
It is not one of the measured tasks; its LEDs are checked from outside.

**Status:** measured in QEMU only. The board run is still open (see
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
| Target | DEVKIT-MPC5744P (`devkit-mpc5744p` machine of the e200 QEMU fork) |
| Kernel | FreeRTOS V11.2.0 and the MPC5744P port of `Hello_World_FreeRTOS`, unchanged |
| Allocation | static only, no heap |
| Compiler | LLVM (`/opt/e200-toolchain`), project default flags: no optimisation |
| QEMU timing | strict lockstep, `-icount shift=4,sleep=off`: 16 ns of virtual time per instruction |
| Lockstep quantum | 10 ms |
| Run length | 12.5 s of virtual time per variant |
| Measurement window | 10 s, from 1 s after the epoch (tick 0) |
| Pin window | 9.9 s (from 1.05 s to 10.95 s of virtual time) |
| Time stamps | PIT_0 channel 1, 40 MHz (25 ns) |
| Deadline timer | PIT_0 channel 2, one-shot |
| Tick | PIT_0 channel 0 |
| Work per release | 100 passes of a busy loop |
| Potentiometer | machine option `potentiometer=1229` (of 4095) |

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
| `tick1k` | 1,000 | 14.0 % | 368.7 / 682.1 µs | 969.2 µs | 55.2 µs | 21,120 |
| `tick10k` | 10,000 | 24.0 % | 42.9 / 79.2 µs | 129.7 µs | 69.7 µs | 0 |
| `idle1k` | 1,000 | 14.1 % | 368.9 / 682.4 µs | 969.4 µs | 55.3 µs | 21,120 |
| `timer1k` | 5,000 | 24.3 % | 24.9 / 46.3 µs | 59.6 µs | 71.2 µs | 0 |
| `tickless` | 4,048 | 24.6 % | 34.1 / 59.7 µs | 69.3 µs | 73.0 µs | 0 |

- **Best timing for rates that don't fit the tick:** `timer1k`, which keeps
  its 1 kHz tick and releases tasks from a hardware deadline timer.
- **Best timing for a rate that fits the tick** (`T100`, and the 1 kHz
  smoke test): the plain 1 kHz tick (`tick1k`).
- **Fewest tick interrupts:** `tickless`, with 48 per second. It times a
  little worse than `timer1k` and costs about the same CPU.
- **Cheapest:** `tick1k`, but it cannot time `T3000` or `T1024`. `idle1k`
  behaves the same, because with this workload it never sleeps.
- **The smoke test works in every variant**, from the lowest priority:
  red beats with 70 ms pulses, a 180 ms gap and a 1000.000 ms beat, each
  to within 0.08 ms; blue is lit 29.6 % of the time for a 30 % setting.

## Interrupts, CPU and simulation speed

| Variant | Interrupts/s | Tick/s | Deadline timer/s | Time in handlers | Idle | Busy | Sleeps/s | Host s for the run | Host s per virtual s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 1,000 | 1,000 | 0 | 0.74 % | 86.0 % | 14.0 % | 0 | 2.92 | 0.233 |
| `tick10k` | 10,000 | 10,000 | 0 | 2.96 % | 76.0 % | 24.0 % | 0 | 4.40 | 0.352 |
| `idle1k` | 1,000 | 1,000 | 0 | 0.77 % | 85.9 % | 14.1 % | 0 | 2.81 | 0.225 |
| `timer1k` | 5,000 | 1,000 | 4,000 | 6.24 % | 75.7 % | 24.3 % | 0 | 3.80 | 0.304 |
| `tickless` | 4,048 | 48 | 4,000 | 5.83 % | 75.4 % | 24.6 % | 3,588 | 3.58 | 0.286 |

- **Interrupts** are counted in the window. There are 4,000 deadline-timer
  interrupts per second for 5,252 releases (4,252 of the workload, 1,000
  of the smoke test). One interrupt handles every release that is due by
  the time its handler runs: releases due at the same instant (every
  smoke-test and `T100` release falls on a `T3000` release), and releases
  that come due while the handler is still running.
- **Time in handlers** runs from a handler's entry to its exit. It leaves
  out the port's entry and exit code and any task switch, so it is a lower
  bound on what an interrupt costs.
- **Idle** is the idle task looping (each pass no longer than twice the
  shortest), plus the time in `wait` less the handlers that ran during it.
  **Busy** is 100 % minus idle, and includes the smoke test.
- **Host time** is the wall-clock time to simulate the 12.5 s run.

## Release latency

Release time minus due time on the exact grid, in µs. No release in any
variant was early: every minimum is above zero.

### Minimum / mean / maximum

| Variant | T3000 | T1024 | T128 | T100 |
| --- | --- | --- | --- | --- |
| `tick1k` | 57.9 / 368.7 / 682.1 | 110.6 / 585.7 / 1081.2 | 141.8 / 591.6 / 1060.6 | 121.4 / 127.6 / 177.1 |
| `tick10k` | 10.4 / 42.9 / 79.2 | 10.3 / 68.3 / 140.0 | 41.5 / 97.6 / 161.8 | 43.1 / 48.5 / 113.3 |
| `idle1k` | 58.2 / 368.9 / 682.4 | 110.8 / 585.9 / 1081.7 | 142.0 / 591.8 / 1060.9 | 121.6 / 127.9 / 177.7 |
| `timer1k` | 21.8 / 24.9 / 46.3 | 21.7 / 29.6 / 81.3 | 57.6 / 69.2 / 108.2 | 64.8 / 70.1 / 136.4 |
| `tickless` | 22.3 / 34.1 / 59.7 | 22.3 / 40.4 / 91.6 | 59.5 / 82.8 / 126.0 | 74.4 / 79.9 / 148.3 |

### Standard deviation

| Variant | T3000 | T1024 | T128 | T100 |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 253.4 | 287.8 | 285.8 | 14.4 |
| `tick10k` | 26.5 | 32.5 | 32.6 | 15.8 |
| `idle1k` | 253.4 | 287.8 | 285.8 | 14.4 |
| `timer1k` | 4.5 | 15.6 | 18.8 | 16.5 |
| `tickless` | 5.1 | 17.4 | 22.5 | 16.9 |

### Spread (maximum minus minimum)

| Variant | T3000 | T1024 | T128 | T100 |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 624.2 | 970.7 | 918.9 | 55.8 |
| `tick10k` | 68.8 | 129.7 | 120.3 | 70.2 |
| `idle1k` | 624.3 | 970.8 | 918.9 | 56.1 |
| `timer1k` | 24.5 | 59.6 | 50.6 | 71.7 |
| `tickless` | 37.4 | 69.3 | 66.4 | 73.9 |

`T100` is the task whose period is a whole number of 1 ms ticks. At a
1 kHz tick it is the only task timed well, and it is timed best there
(14.4 µs standard deviation, against 15.8 µs at 10 kHz and 16.5 µs with
the deadline timer). Its release shares a tick or an interrupt with
releases of every faster task and runs after them.

## Release periods

Time from one release of a task to the next, in µs (minimum / maximum).

| Variant | T3000 (333.3) | T1024 (976.6) | T128 (7812.5) | T100 (10000.0) |
| --- | --- | --- | --- | --- |
| `tick1k` | 21.4 / 957.5 | 21.7 / 1003.3 | 6998.2 / 8002.0 | 9944.2 / 10057.7 |
| `tick10k` | 296.2 / 402.2 | 864.4 / 1002.2 | 7765.8 / 7932.8 | 9929.8 / 10071.9 |
| `idle1k` | 21.4 / 957.6 | 21.7 / 1003.4 | 6998.0 / 8002.0 | 9944.0 / 10057.8 |
| `timer1k` | 308.8 / 357.4 | 917.1 / 1003.1 | 7762.0 / 7863.1 | 9928.6 / 10073.9 |
| `tickless` | 305.2 / 361.5 | 916.7 / 1006.7 | 7755.0 / 7870.0 | 9926.1 / 10076.2 |

At 1 kHz, `T3000` runs in bursts. Three releases come back to back in the
same tick (21.4 µs apart, the time one release takes), then nothing until
the next tick. `T1024` and `T128` alternate between a whole number of ticks
below and above their period.

## Missed releases

A release is missed when it comes more than one period after its due time,
or when the deadline timer has to skip it.

| Variant | T3000 | T1024 | T128 | T100 | Total | Share of 42,520 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 20,000 | 1,120 | 0 | 0 | 21,120 | 49.7 % |
| `tick10k` | 0 | 0 | 0 | 0 | 0 | 0 % |
| `idle1k` | 20,000 | 1,120 | 0 | 0 | 21,120 | 49.7 % |
| `timer1k` | 0 | 0 | 0 | 0 | 0 | 0 % |
| `tickless` | 0 | 0 | 0 | 0 | 0 | 0 % |

At 1 kHz, two of every three `T3000` releases come a third or two thirds of
a tick after they are due, which is more than its 333 µs period. Every
variant still makes exactly the right number of releases: rate × 10 s for
each task. So the average rate is exact everywhere; only the timing within
it differs.

## Pin timing

The QEMU harness reports every change of the RGB LED with its virtual
time, which measures from outside the firmware. Green toggles at every
release of `T1024`. Each edge's phase is taken against the first edge plus
n periods, over the 9.9 s pin window. Red and blue belong to the smoke
test (next section).

| Variant | T1024 p2p | T1024 std | T1024 edges |
| --- | ---: | ---: | ---: |
| `tick1k` | 969.2 | 287.5 | 10,137 |
| `tick10k` | 129.7 | 32.5 | 10,138 |
| `idle1k` | 969.4 | 287.5 | 10,137 |
| `timer1k` | 59.6 | 15.7 | 10,138 |
| `tickless` | 69.3 | 18.0 | 10,138 |

Peak-to-peak (p2p) and standard deviation (std) are in µs. The pin
figures agree with the firmware's own `T1024` latency figures to within a
fraction of a microsecond, so the two measurements check each other.

## The smoke test: heartbeat and potentiometer

### Red: the heartbeat

From the red LED's edges in the pin window: whole beats, whether the edges
follow on/off/on/off, the measured widths (ms, minimum / maximum, with the
ideal in brackets), and each edge's phase against the ideal pattern.

| Variant | Beats | Pattern | Lub ms (70) | Gap ms (180) | Dub ms (70) | Beat ms (1000) | Edge phase p2p µs | Edge phase std µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 9 | yes | 69.945 / 69.945 | 180.055 / 180.055 | 69.945 / 69.945 | 1000.000 / 1000.000 | 55.2 | 27.4 |
| `tick10k` | 9 | yes | 69.930 / 69.931 | 180.069 / 180.070 | 69.930 / 69.931 | 1000.000 / 1000.000 | 69.7 | 34.7 |
| `idle1k` | 9 | yes | 69.945 / 69.946 | 180.055 / 180.055 | 69.945 / 69.946 | 1000.000 / 1000.000 | 55.3 | 27.4 |
| `timer1k` | 9 | yes | 69.929 / 69.929 | 180.071 / 180.071 | 69.929 / 69.930 | 999.999 / 1000.001 | 71.2 | 35.3 |
| `tickless` | 9 | yes | 69.927 / 69.927 | 180.073 / 180.073 | 69.927 / 69.927 | 1000.000 / 1000.000 | 73.0 | 36.4 |

- **The beat period is exact** (1000.000 ms) in every variant: each beat
  starts on the same millisecond of the release grid, and that release's
  latency repeats from beat to beat.
- **The pulses are 55 to 73 µs short of 70 ms.** The `on` edges fall at
  0 and 250 ms, which are also whole periods of `T1024` (1024 and 256
  periods) and `T128` (128 and 32): those tasks are released in the same
  tick or interrupt and run first, at higher priority. The `off` edges at
  70 and 320 ms share less, so they come sooner after their due time.
- **The 9.9 s window holds 9 whole beats.** It starts 50 ms into a beat,
  so the first beat counted is the next one.

At the lowest priority, below a workload that keeps the CPU 14 to 25 %
busy, the LED shows the Linux heartbeat pattern to within 0.1 ms, far
below what an eye can see.

### Blue: the potentiometer

The machine's potentiometer is at 1229 of 4095, so blue should be lit
3 ms of every 10 ms (30 %).

| Variant | Lit | Pulse ms min / max | Period ms min / max | Edges |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 29.65 % | 2.912 / 3.000 | 9.944 / 10.056 | 1,980 |
| `tick10k` | 29.64 % | 2.929 / 3.000 | 9.930 / 10.070 | 1,980 |
| `idle1k` | 29.65 % | 2.911 / 3.000 | 9.944 / 10.056 | 1,980 |
| `timer1k` | 29.62 % | 2.893 / 3.013 | 9.929 / 10.071 | 1,980 |
| `tickless` | 29.61 % | 2.891 / 3.012 | 9.927 / 10.073 | 1,980 |

- **Every period is 10 ms** to within the release jitter, and every pulse
  is 3 ms to within 0.11 ms: the ADC reads the pot and the duty follows.
- **Blue is lit 29.6 % rather than 30 %.** The `on` edges fall on whole
  10 ms, where the thread also reads the ADC and shares its release with
  `T100` (every 10 ms) and every thirtieth `T3000`; the `off` edges, 3 ms
  later, share less, so the pulse is a little short.

## Raw counters

`bench_diag` at the end of each run. Counts are PIT counts (25 ns) summed
over the 10 s window, which is 400,000,000 counts long. The epoch is in
PIT counts since the time stamp timer started.

| Variant | Epoch | Idle hook calls | Idle spinning | Idle in `wait` | In handlers |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 4,215 | 2,737,508 | 343,826,586 | 0 | 2,974,838 |
| `tick10k` | 4,215 | 2,514,292 | 303,891,871 | 0 | 11,839,838 |
| `idle1k` | 4,215 | 2,294,124 | 343,474,632 | 0 | 3,084,620 |
| `timer1k` | 4,371 | 2,439,123 | 302,701,688 | 0 | 24,954,734 |
| `tickless` | 4,371 | 36,050 | 10,987,941 | 290,458,876 | 23,302,145 |

## Findings

1. **The deadline timer, not stopping the tick, is what times releases
   precisely.** `timer1k` keeps its 1 kHz tick and has the lowest jitter
   for every rate that does not fit the tick: `T3000` 4.5 µs standard
   deviation, against 26.5 µs at 10 kHz and 253 µs at 1 kHz.
2. **For a rate that fits the tick, the tick is best.** `T100` has a
   14.4 µs standard deviation at a 1 kHz tick, against 16.5 µs with the
   deadline timer and 15.8 µs at 10 kHz. The smoke test's heartbeat edges
   agree: 55 µs peak-to-peak at 1 kHz, 70 to 73 µs otherwise.
3. **A low-priority 1 kHz thread is enough for a smoke test.** Below every
   measured task, it keeps the heartbeat's beat at 1000.000 ms and its
   worst edge within 73 µs of the ideal, and blue's 10 ms PWM within
   0.11 ms, with any of the five kernels.
4. **A 1 kHz tick cannot time rates that are not multiples of 1 ms.**
   `T3000` releases in bursts of three per tick, up to two thirds of a
   tick late. `T1024` and `T128` drift up to one tick late. In `tick1k`,
   21,120 of the 42,520 releases (49.7 %) came more than a period late.
5. **A faster tick buys precision with overhead.** `tick10k` misses
   nothing, but its 10,000 interrupts per second raise CPU use from 14.0 %
   to 24.0 %. That is as much as the deadline timer costs, with about six
   times the deadline timer's jitter on `T3000`.
6. **The deadline timer is not free.** It takes 4,000 interrupts per
   second here instead of 1,000 ticks. Time in handlers goes from 0.74 %
   to 6.24 % with unoptimised code.
7. **Tickless idle does nothing for this workload.** In `idle1k` some task
   is always due within one tick, so the kernel never has the two idle
   ticks it needs before it sleeps. Its results match `tick1k`.
8. **Stopping the tick costs wake-up latency.** `tickless` takes 95 % fewer
   tick interrupts than `timer1k` (48 per second, against 1,000) and
   sleeps 3,588 times a second. Every wake-up goes through the sleep exit
   (tick step, tick restart) before the task runs. That adds about 9 µs to
   the mean latency (`T3000`: 34.1 against 24.9 µs) and a little jitter.
   CPU use barely changes (24.6 % against 24.3 %).
9. **Sleeping made the simulation only a little faster.** QEMU runs the
   spinning idle loop cheaply, and interrupts cost the most. `tickless`
   simulates 6 % faster than `timer1k` (0.286 against 0.304 host seconds
   per virtual second), but `tick1k` is fastest (0.233).

## The claims for a fully tickless kernel

How this benchmark bears on the usual arguments for a fully tickless
FreeRTOS on the MPC5744P.

| Claim | What TickBench shows |
| --- | --- |
| Removing the periodic tick makes timing more deterministic | The deadline timer gives the determinism, and works with the tick running (`timer1k`). Stopping the tick then added about 9 µs of mean latency and some jitter (`tickless`). For a tick-aligned rate such as `T100`, the plain tick timed best. |
| Recovered CPU bandwidth | The 1 kHz tick costs about 0.7 % in handlers. Hardware-timed releases cost more (6 %), because releases get their own interrupts. CPU use rose from 14 % to 24 %. |
| Arbitrary task rates | Confirmed: 128, 1024 and 3000 Hz run with no missed release and microsecond jitter. That comes from the deadline timer, which a ticking kernel can use as well. |
| Tickless idle saves interrupts | Only when tasks leave two whole ticks idle. With tasks at or above the tick rate, standard tickless idle never sleeps (`idle1k`). |
| Faster SIL simulation | Only slightly: `tickless` simulated 6 % faster than `timer1k`, and the ticking `tick1k` was fastest of all. It can help more with long idle gaps. |
| "80,000-fold" timing resolution (1 ms tick against a 12.5 ns timer) | That is what the timer can count, not how precisely tasks run. The measured release spread is microseconds to tens of microseconds, set by interrupt and switch latency and by priorities. |

Corrections to points often made in that argument:

- **1,024 Hz on an 80 MHz timer** is exact (78,125 counts), not rounded. On
  the 40 MHz PIT used here it is 39,062.5 counts, so the grid alternates
  39,062 and 39,063 and never drifts.
- **STM_0 is a 32-bit counter.** At 80 MHz it wraps every 53.7 s, so a
  64-bit monotonic clock needs a software extension. TickBench extends
  PIT_0 channel 1, which wraps every 107 s, and makes sure no sleep lasts
  longer than one second. STM_0 is also not modelled in the QEMU fork,
  which is why the PIT is used.
- **Mainline FreeRTOS has no fully tickless mode.** The kernel counts time
  in ticks throughout, so a fully tickless kernel is a fork that has to be
  maintained and verified. FreeRTOS is not ISO 26262 qualified in any case;
  SAFERTOS is.

## Related measurement: Heartbeat

The Heartbeat example (`../Heartbeat`) runs eight tasks whose periods are
all whole milliseconds, at a 1 kHz tick, in the same QEMU set-up. Over 60 s:

| Task | Period | Period spread (p2p) | Worst phase error |
| --- | ---: | ---: | ---: |
| `HeartbeatU32Task` | 10 ms | 18.6 µs | -7.8 µs |
| `HeartbeatU16Task` | 100 ms | 15.7 µs | -4.9 µs |
| `LedRedTask` | 500 ms | 20.9 µs | -17.7 µs |
| `LedGreenTask` | 250 ms | 132.0 µs | -60.4 µs |
| `LedBlueTask` | 125 ms | 258.7 µs | -103.9 µs |

The tick does not round any of those periods. The largest jitter, about
130 µs for blue, comes from the order in which tasks released on the same
tick run, not from the tick interrupt. A tickless kernel would release
those tasks at the same instants, so they would compete in the same way.
TickBench's `T100` shows the same thing: at a rate that fits the tick, the
tick times it best.

## Limits of these results

- **QEMU, not silicon.** Every instruction takes 16 ns of virtual time;
  the 160 MHz e200z4 runs most instructions faster. The code is
  unoptimised. Absolute latencies and CPU percentages are several times
  what the board will show. The ranking between variants is the result.
- **No caches, pipelines or bus contention** are modelled, so their effect
  on interrupt cost does not appear.
- **One workload.** A workload with long idle gaps (rates well below the
  tick) would let `idle1k` and `tickless` sleep longer, and save more.
- **The smoke test is in every variant.** Its 1 kHz releases are part of
  the interrupts, the time in handlers and the busy figure, and, being
  released on the tick or the deadline timer like the workload, it keeps
  `tickless` from sleeping longer than 1 ms.
- **Handler time is a lower bound**: it leaves out the port's interrupt
  entry and exit and the task switch.
- **The `wait` instruction:** QEMU leaves `wait` on any pending interrupt.
  On the board the firmware enables interrupts before `wait` and lets a
  handler step over it, so it does not depend on that behaviour, but this
  is not yet confirmed on hardware.
- **The ADC in QEMU** returns the pot setting at once and exactly; on the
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
make bench QEMU_SRC=/path/to/qemu-powerpc-e200-eabi
```

That builds the five variants into `bench/`, runs each in QEMU and writes
`bench/results.json` and `bench/results.md`. `results.md` holds every
table of this document's sections 3 to 9. QEMU runs in lockstep, so the
same build gives the same figures; the host times vary with the machine.

```bash
make sil-test QEMU_SRC=/path/to/qemu-powerpc-e200-eabi
```

runs the 46 checks behind these figures.
