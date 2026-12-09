# TickBench results

Does a tickless FreeRTOS kernel time periodic tasks better than a ticking
one on the MPC5744P? These are the measurements from the five TickBench
variants in QEMU, with what they mean for the claims commonly made for a
fully tickless kernel. They include the 1 kHz task that beats the red LED
at 1 Hz. [README.md](README.md) describes how the benchmark works.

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
8. [The heartbeat on the red LED](#the-heartbeat-on-the-red-led)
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

### Workload

| Task | Rate | Period | Priority | Pin | Releases in 10 s |
| --- | ---: | ---: | ---: | --- | ---: |
| `T3000` | 3000 Hz | 333.333 µs | 7 | blue, PC13, toggles | 30,000 |
| `T1024` | 1024 Hz | 976.5625 µs | 6 | green, PC12, toggles | 10,240 |
| `Heart` | 1000 Hz | 1 ms | 5 | red, PC11, heartbeat | 10,000 |
| `T128` | 128 Hz | 7.8125 ms | 4 | - | 1,280 |
| `T100` | 100 Hz | 10 ms | 3 | - | 1,000 |
| **Total** | | | | | **52,520** |

Release n of a task at rate r is due at `epoch + ceil(n × 40 MHz / r)`
PIT counts. **Latency** is the release time minus that due time. It
includes the rounding to a tick as well as scheduling delay.

### The heartbeat

`Heart` sets the red LED at each release from its release number n (n ms
after the epoch). The pattern is that of Linux's heartbeat LED trigger
(`drivers/leds/trigger/ledtrig-heartbeat.c`) with a 1 s period: on for
70 ms, off until a quarter period, on for 70 ms again, off for the rest.

| Edge | Ideal time in the beat | Level |
| --- | ---: | --- |
| "lub" starts | 0 ms | on |
| "lub" ends | 70 ms | off |
| "dub" starts | 250 ms | on |
| "dub" ends | 320 ms | off |
| next beat | 1000 ms | on |

### Variants

| Variant | Tick | Tasks released by | Idle task |
| --- | --- | --- | --- |
| `tick1k` | 1 kHz | `xTaskDelayUntil`, ceil(n × 1000 / r) ticks | spins |
| `tick10k` | 10 kHz | `xTaskDelayUntil`, ceil(n × 10000 / r) ticks | spins |
| `idle1k` | 1 kHz | as `tick1k` | FreeRTOS tickless idle, `wait` |
| `timer1k` | 1 kHz | deadline timer, task notification | spins |
| `tickless` | 1 kHz, stopped while idle | deadline timer, task notification | tickless idle, `wait` |

## Summary

| Variant | Interrupts/s | Busy | T3000 latency, mean / max | T3000 pin jitter (p2p) | Heartbeat pin jitter (p2p) | Missed releases |
| --- | ---: | ---: | --- | ---: | ---: | ---: |
| `tick1k` | 1,000 | 16.4 % | 368.9 / 682.1 µs | 623.7 µs | 24.9 µs | 21,120 |
| `tick10k` | 10,000 | 26.4 % | 42.9 / 79.2 µs | 68.8 µs | 33.7 µs | 0 |
| `idle1k` | 1,000 | 16.5 % | 369.2 / 682.4 µs | 623.7 µs | 25.1 µs | 21,120 |
| `timer1k` | 5,000 | 26.7 % | 24.9 / 46.2 µs | 24.5 µs | 39.8 µs | 0 |
| `tickless` | 4,048 | 25.6 % | 34.1 / 59.7 µs | 37.4 µs | 41.8 µs | 0 |

- **Best timing for rates that don't fit the tick:** `timer1k`, which keeps
  its 1 kHz tick and releases tasks from a hardware deadline timer.
- **Best timing for the 1 kHz heartbeat:** the plain 1 kHz tick
  (`tick1k`).
- **Fewest tick interrupts:** `tickless`, with 48 per second. It times a
  little worse than `timer1k` and costs about the same CPU.
- **Cheapest:** `tick1k`, but it cannot time `T3000` or `T1024`. `idle1k`
  behaves the same, because with this workload it never sleeps.
- **The heartbeat** is exact in every variant: 70 ms pulses, a 180 ms gap
  and a 1000.000 ms beat, each to within 0.05 ms.

## Interrupts, CPU and simulation speed

| Variant | Interrupts/s | Tick/s | Deadline timer/s | Time in handlers | Idle | Busy | Sleeps/s | Host s for the run | Host s per virtual s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 1,000 | 1,000 | 0 | 0.74 % | 83.6 % | 16.4 % | 0 | 4.41 | 0.353 |
| `tick10k` | 10,000 | 10,000 | 0 | 2.95 % | 73.6 % | 26.4 % | 0 | 6.17 | 0.494 |
| `idle1k` | 1,000 | 1,000 | 0 | 0.77 % | 83.5 % | 16.5 % | 0 | 4.56 | 0.365 |
| `timer1k` | 5,000 | 1,000 | 4,000 | 6.24 % | 73.3 % | 26.7 % | 0 | 5.56 | 0.445 |
| `tickless` | 4,048 | 48 | 4,000 | 5.83 % | 74.4 % | 25.6 % | 3,564 | 5.29 | 0.423 |

- **Interrupts** are counted in the window. There are 4,000 deadline-timer
  interrupts per second for 5,252 releases. One interrupt handles every
  release that is due by the time its handler runs: releases due at the
  same instant (every `Heart` and `T100` release falls on a `T3000`
  release), and releases that come due while the handler is still running.
- **Time in handlers** runs from a handler's entry to its exit. It leaves
  out the port's entry and exit code and any task switch, so it is a lower
  bound on what an interrupt costs.
- **Idle** is the idle task looping (each pass no longer than twice the
  shortest), plus the time in `wait` less the handlers that ran during it.
  **Busy** is 100 % minus idle.
- **Host time** is the wall-clock time to simulate the 12.5 s run.

## Release latency

Release time minus due time on the exact grid, in µs. No release in any
variant was early: every minimum is above zero.

### Minimum / mean / maximum

| Variant | T3000 | T1024 | Heart | T128 | T100 |
| --- | --- | --- | --- | --- | --- |
| `tick1k` | 58.4 / 368.9 / 682.1 | 111.4 / 586.4 / 1082.1 | 120.3 / 121.5 / 147.4 | 174.5 / 624.1 / 1093.2 | 153.7 / 160.2 / 210.4 |
| `tick10k` | 10.4 / 42.9 / 79.2 | 10.3 / 68.4 / 140.3 | 41.6 / 45.2 / 77.6 | 41.8 / 102.6 / 175.6 | 74.8 / 81.0 / 145.8 |
| `idle1k` | 58.6 / 369.2 / 682.4 | 111.7 / 586.6 / 1082.2 | 120.6 / 121.7 / 147.7 | 174.8 / 624.4 / 1093.5 | 154.0 / 160.4 / 210.7 |
| `timer1k` | 21.8 / 24.9 / 46.2 | 21.7 / 29.6 / 81.5 | 60.8 / 65.5 / 113.7 | 57.9 / 73.1 / 137.5 | 97.2 / 104.8 / 169.5 |
| `tickless` | 22.3 / 34.1 / 59.7 | 22.3 / 40.2 / 91.8 | 63.7 / 74.6 / 123.5 | 68.8 / 89.3 / 158.6 | 106.8 / 114.6 / 181.3 |

### Standard deviation

| Variant | T3000 | T1024 | Heart | T128 | T100 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 253.2 | 287.8 | 3.7 | 285.8 | 14.5 |
| `tick10k` | 26.5 | 32.5 | 10.0 | 36.1 | 16.6 |
| `idle1k` | 253.2 | 287.8 | 3.7 | 285.8 | 14.5 |
| `timer1k` | 4.5 | 15.6 | 12.8 | 23.7 | 18.7 |
| `tickless` | 5.1 | 17.7 | 13.9 | 29.5 | 19.1 |

### Spread (maximum minus minimum)

| Variant | T3000 | T1024 | Heart | T128 | T100 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 623.8 | 970.7 | 27.1 | 918.7 | 56.8 |
| `tick10k` | 68.8 | 130.0 | 36.0 | 133.8 | 71.1 |
| `idle1k` | 623.8 | 970.6 | 27.1 | 918.8 | 56.8 |
| `timer1k` | 24.5 | 59.8 | 52.9 | 79.6 | 72.3 |
| `tickless` | 37.4 | 69.5 | 59.8 | 89.8 | 74.5 |

`Heart` and `T100` are the tasks whose periods are a whole number of 1 ms
ticks. At a 1 kHz tick they are the only tasks timed well. `Heart` is
timed best of all there: it is released on every tick, right after the
tick handler and the `T3000` and `T1024` releases of that tick. With the
deadline timer, `Heart` gains nothing. Its release shares an interrupt
with every third `T3000` release and runs after it, and the
higher-priority tasks' work around it varies more.

## Release periods

Time from one release of a task to the next, in µs (minimum / maximum).

| Variant | T3000 (333.3) | T1024 (976.6) | Heart (1000.0) | T128 (7812.5) | T100 (10000.0) |
| --- | --- | --- | --- | --- | --- |
| `tick1k` | 21.6 / 957.1 | 21.8 / 1003.4 | 973.1 / 1028.1 | 6998.0 / 8002.1 | 9943.5 / 10059.7 |
| `tick10k` | 296.2 / 402.1 | 863.7 / 1003.9 | 965.6 / 1037.8 | 7729.0 / 7932.7 | 9929.1 / 10073.9 |
| `idle1k` | 21.6 / 957.1 | 21.8 / 1003.4 | 973.1 / 1028.1 | 6997.9 / 8002.1 | 9943.5 / 10059.7 |
| `timer1k` | 308.9 / 357.8 | 916.9 / 1003.2 | 976.0 / 1052.9 | 7733.0 / 7894.0 | 9927.8 / 10075.7 |
| `tickless` | 305.2 / 361.5 | 916.5 / 1006.7 | 975.1 / 1052.9 | 7722.7 / 7902.3 | 9925.6 / 10077.9 |

At 1 kHz, `T3000` runs in bursts. Three releases come back to back in the
same tick (21.6 µs apart, the time one release takes), then nothing until
the next tick. `T1024` and `T128` alternate between a whole number of ticks
below and above their period.

## Missed releases

A release is missed when it comes more than one period after its due time,
or when the deadline timer has to skip it.

| Variant | T3000 | T1024 | Heart | T128 | T100 | Total | Share of 52,520 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 20,000 | 1,120 | 0 | 0 | 0 | 21,120 | 40.2 % |
| `tick10k` | 0 | 0 | 0 | 0 | 0 | 0 | 0 % |
| `idle1k` | 20,000 | 1,120 | 0 | 0 | 0 | 21,120 | 40.2 % |
| `timer1k` | 0 | 0 | 0 | 0 | 0 | 0 | 0 % |
| `tickless` | 0 | 0 | 0 | 0 | 0 | 0 | 0 % |

At 1 kHz, two of every three `T3000` releases come a third or two thirds of
a tick after they are due, which is more than its 333 µs period. Every
variant still makes exactly the right number of releases: rate × 10 s for
each task. So the average rate is exact everywhere; only the timing within
it differs.

## Pin timing

The QEMU harness reports every change of the RGB LED with its virtual
time, which measures from outside the firmware. Blue and green toggle at
every release of `T3000` and `T1024`. Each edge's phase is taken against
the first edge plus n periods, over the 9.9 s pin window.

| Variant | T3000 p2p | T1024 p2p | T3000 std | T1024 std | T3000 edges | T1024 edges |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 623.7 | 969.3 | 253.2 | 287.5 | 29,700 | 10,137 |
| `tick10k` | 68.8 | 129.9 | 26.5 | 32.5 | 29,700 | 10,138 |
| `idle1k` | 623.7 | 969.2 | 253.2 | 287.5 | 29,700 | 10,137 |
| `timer1k` | 24.5 | 59.8 | 4.6 | 15.8 | 29,700 | 10,138 |
| `tickless` | 37.4 | 69.5 | 5.1 | 18.2 | 29,700 | 10,138 |

Peak-to-peak (p2p) and standard deviation (std) are in µs. The pin
figures agree with the firmware's own latency figures to within a
fraction of a microsecond, so the two measurements check each other.

## The heartbeat on the red LED

From the red LED's edges in the pin window: whole beats, whether the edges
follow on/off/on/off, the measured widths (ms, minimum / maximum, with the
ideal in brackets), and each edge's phase against the ideal pattern.

| Variant | Beats | Pattern | Lub ms (70) | Gap ms (180) | Dub ms (70) | Beat ms (1000) | Edge phase p2p µs | Edge phase std µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 9 | yes | 69.976 / 69.976 | 180.024 / 180.025 | 69.975 / 69.976 | 1000.000 / 1000.000 | 24.9 | 12.1 |
| `tick10k` | 9 | yes | 69.967 / 69.967 | 180.034 / 180.034 | 69.966 / 69.967 | 1000.000 / 1000.000 | 33.7 | 16.7 |
| `idle1k` | 9 | yes | 69.976 / 69.976 | 180.024 / 180.025 | 69.975 / 69.976 | 1000.000 / 1000.000 | 25.1 | 12.2 |
| `timer1k` | 9 | yes | 69.960 / 69.961 | 180.039 / 180.040 | 69.960 / 69.961 | 1000.000 / 1000.000 | 39.8 | 19.7 |
| `tickless` | 9 | yes | 69.958 / 69.958 | 180.042 / 180.042 | 69.958 / 69.958 | 1000.000 / 1000.000 | 41.8 | 20.8 |

- **The beat period is exact** (1000.000 ms) in every variant: each beat
  starts on the same millisecond of the release grid, and that release's
  latency repeats from beat to beat.
- **The pulses are 24 to 42 µs short of 70 ms.** The `on` edges fall on
  releases at 0 and 250 ms, which share their tick or interrupt with more
  releases of other tasks (`T100` every 10 ms, `T128` and `T1024` now and
  then) than the `off` edges at 70 and 320 ms. So an `on` edge is a few
  tens of µs later than the following `off` edge's offset would suggest.
- **The 9.9 s window holds 9 whole beats.** It starts 50 ms into a beat,
  so the first beat counted is the next one.

At 2 µs resolution, which is better than any eye or camera, the LED shows
the Linux heartbeat pattern exactly.

## Raw counters

`bench_diag` at the end of each run. Counts are PIT counts (25 ns) summed
over the 10 s window, which is 400,000,000 counts long. The epoch is in
PIT counts since the time stamp timer started.

| Variant | Epoch | Idle hook calls | Idle spinning | Idle in `wait` | In handlers |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 4,220 | 2,662,948 | 334,426,205 | 0 | 2,974,865 |
| `tick10k` | 4,220 | 2,437,538 | 294,436,360 | 0 | 11,810,010 |
| `idle1k` | 4,220 | 2,231,620 | 334,074,032 | 0 | 3,084,665 |
| `timer1k` | 4,380 | 2,362,921 | 293,127,200 | 0 | 24,957,077 |
| `tickless` | 4,380 | 35,640 | 16,711,149 | 281,029,091 | 23,317,875 |

## Findings

1. **The deadline timer, not stopping the tick, is what times releases
   precisely.** `timer1k` keeps its 1 kHz tick and has the lowest jitter
   for every rate that does not fit the tick: `T3000` 4.5 µs standard
   deviation, against 26.5 µs at 10 kHz and 253 µs at 1 kHz.
2. **For a rate that fits the tick, the tick is best.** The 1 kHz `Heart`
   task has a 3.7 µs standard deviation at a 1 kHz tick, against 12.8 µs
   with the deadline timer and 10.0 µs at 10 kHz.
3. **The heartbeat is exact in every variant.** Its beat period is
   1000.000 ms and its worst edge is 42 µs off the ideal pattern, far
   below what an eye can see. A 1 kHz task is all a visible LED pattern
   needs, with any of the five kernels.
4. **A 1 kHz tick cannot time rates that are not multiples of 1 ms.**
   `T3000` releases in bursts of three per tick, up to two thirds of a
   tick late. `T1024` and `T128` drift up to one tick late. In `tick1k`,
   21,120 of the 52,520 releases (40.2 %) came more than a period late.
5. **A faster tick buys precision with overhead.** `tick10k` misses
   nothing, but its 10,000 interrupts per second raise CPU use from 16.4 %
   to 26.4 %. That is as much as the deadline timer costs, with about six
   times the deadline timer's jitter on `T3000`.
6. **The deadline timer is not free.** It takes 4,000 interrupts per
   second here instead of 1,000 ticks. Time in handlers goes from 0.74 %
   to 6.24 % with unoptimised code.
7. **Tickless idle does nothing for this workload.** In `idle1k` some task
   is always due within one tick, so the kernel never has the two idle
   ticks it needs before it sleeps. Its results match `tick1k`.
8. **Stopping the tick costs wake-up latency.** `tickless` takes 95 % fewer
   tick interrupts than `timer1k` (48 per second, against 1,000) and
   sleeps 3,564 times a second. Every wake-up goes through the sleep exit
   (tick step, tick restart) before the task runs. That adds about 9 µs to
   the mean latency (`T3000`: 34.1 against 24.9 µs) and a little jitter.
   CPU use barely changes (25.6 % against 26.7 %).
9. **Sleeping made the simulation only a little faster.** QEMU runs the
   spinning idle loop cheaply, and interrupts cost the most. `tickless`
   simulates 5 % faster than `timer1k` (0.423 against 0.445 host seconds
   per virtual second), but `tick1k` is fastest (0.353).

## The claims for a fully tickless kernel

How this benchmark bears on the usual arguments for a fully tickless
FreeRTOS on the MPC5744P.

| Claim | What TickBench shows |
| --- | --- |
| Removing the periodic tick makes timing more deterministic | The deadline timer gives the determinism, and works with the tick running (`timer1k`). Stopping the tick then added about 9 µs of mean latency and some jitter (`tickless`). For a tick-aligned rate such as the 1 kHz heartbeat, the plain tick timed best. |
| Recovered CPU bandwidth | The 1 kHz tick costs about 0.7 % in handlers. Hardware-timed releases cost more (6 %), because releases get their own interrupts. CPU use rose from 16 % to 26 %. |
| Arbitrary task rates | Confirmed: 128, 1024 and 3000 Hz run with no missed release and microsecond jitter. That comes from the deadline timer, which a ticking kernel can use as well. |
| Tickless idle saves interrupts | Only when tasks leave two whole ticks idle. With tasks at or above the tick rate, standard tickless idle never sleeps (`idle1k`). |
| Faster SIL simulation | Only slightly: `tickless` simulated 5 % faster than `timer1k`, and the ticking `tick1k` was fastest of all. It can help more with long idle gaps. |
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
TickBench's `Heart` task shows the same thing: at a rate that fits the
tick, the tick times it best.

## Limits of these results

- **QEMU, not silicon.** Every instruction takes 16 ns of virtual time;
  the 160 MHz e200z4 runs most instructions faster. The code is
  unoptimised. Absolute latencies and CPU percentages are several times
  what the board will show. The ranking between variants is the result.
- **No caches, pipelines or bus contention** are modelled, so their effect
  on interrupt cost does not appear.
- **One workload.** A workload with long idle gaps (rates well below the
  tick) would let `idle1k` and `tickless` sleep longer, and save more.
- **Handler time is a lower bound**: it leaves out the port's interrupt
  entry and exit and the task switch.
- **The `wait` instruction:** QEMU leaves `wait` on any pending interrupt.
  On the board the firmware enables interrupts before `wait` and lets a
  handler step over it, so it does not depend on that behaviour, but this
  is not yet confirmed on hardware.

## On the board

Not yet run. For each variant:

1. `make flash VARIANT=<variant>`. The red LED should beat at once: two
   quick pulses, then a pause, once a second.
2. Run for at least 11 s, halt the core, and dump `bench_diag` (296 bytes,
   for example `x/74xw &bench_diag` in GDB).
3. Decode the dump with `decode_diag()` in `tools/bench_sil.py`.
4. Record PC11, PC12 and PC13 with a logic analyser at 1 MHz or faster for
   the pin timing and the heartbeat pattern.

| Variant | Interrupts/s | Busy | T3000 latency mean / max | T3000 pin p2p | Heartbeat lub / gap / dub ms | Missed | Date, board, commit |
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
same build gives the same figures.

```bash
make sil-test QEMU_SRC=/path/to/qemu-powerpc-e200-eabi
```

runs the 41 checks behind these figures.
