# TickBench results

Does a tickless FreeRTOS kernel time periodic tasks better than a ticking
one on the MPC5744P? These are the measurements from the five TickBench
variants in QEMU, with what they mean for the claims commonly made for a
fully tickless kernel. [README.md](README.md) describes how the benchmark
works.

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
8. [Raw counters](#raw-counters)
9. [Findings](#findings)
10. [The claims for a fully tickless kernel](#the-claims-for-a-fully-tickless-kernel)
11. [Related measurement: Heartbeat](#related-measurement-heartbeat)
12. [Limits of these results](#limits-of-these-results)
13. [On the board](#on-the-board)
14. [Reproducing](#reproducing)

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
| Time stamps | PIT_0 channel 1, 40 MHz (25 ns) |
| Deadline timer | PIT_0 channel 2, one-shot |
| Tick | PIT_0 channel 0 |
| Work per release | 100 passes of a busy loop |

### Workload

| Task | Rate | Period | Priority | Pin | Releases in 10 s |
| --- | ---: | ---: | ---: | --- | ---: |
| `T3000` | 3000 Hz | 333.333 µs | 6 | blue, PC13 | 30,000 |
| `T1024` | 1024 Hz | 976.5625 µs | 5 | green, PC12 | 10,240 |
| `T128` | 128 Hz | 7.8125 ms | 4 | red, PC11 | 1,280 |
| `T100` | 100 Hz | 10 ms | 3 | - | 1,000 |
| **Total** | | | | | **42,520** |

Release n of a task at rate r is due at `epoch + ceil(n × 40 MHz / r)`
PIT counts. **Latency** is the release time minus that due time. It
includes the rounding to a tick as well as scheduling delay.

### Variants

| Variant | Tick | Tasks released by | Idle task |
| --- | --- | --- | --- |
| `tick1k` | 1 kHz | `xTaskDelayUntil`, ceil(n × 1000 / r) ticks | spins |
| `tick10k` | 10 kHz | `xTaskDelayUntil`, ceil(n × 10000 / r) ticks | spins |
| `idle1k` | 1 kHz | as `tick1k` | FreeRTOS tickless idle, `wait` |
| `timer1k` | 1 kHz | deadline timer, task notification | spins |
| `tickless` | 1 kHz, stopped while idle | deadline timer, task notification | tickless idle, `wait` |

## Summary

| Variant | Interrupts/s | Busy | T3000 latency, mean / max | T3000 pin jitter (p2p) | Missed releases |
| --- | ---: | ---: | --- | ---: | ---: |
| `tick1k` | 1,000 | 13.0 % | 367.2 / 680.6 µs | 624.0 µs | 21,120 |
| `tick10k` | 10,000 | 23.0 % | 42.4 / 79.2 µs | 70.4 µs | 0 |
| `idle1k` | 1,000 | 13.1 % | 367.5 / 680.9 µs | 624.0 µs | 21,120 |
| `timer1k` | 5,000 | 22.6 % | 22.4 / 40.1 µs | 19.4 µs | 0 |
| `tickless` | 4,048 | 22.3 % | 31.3 / 53.4 µs | 32.1 µs | 0 |

- **Best timing:** `timer1k`, which keeps its 1 kHz tick and releases
  tasks from a hardware deadline timer.
- **Fewest tick interrupts:** `tickless`, with 48 per second. It times a
  little worse than `timer1k` and costs the same CPU.
- **Cheapest:** `tick1k`, but it cannot time `T3000` or `T1024`.
  `idle1k` behaves the same, because with this workload it never sleeps.

## Interrupts, CPU and simulation speed

| Variant | Interrupts/s | Tick/s | Deadline timer/s | Time in handlers | Idle | Busy | Sleeps/s | Host s per virtual s | Virtual s per host s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 1,000 | 1,000 | 0 | 0.59 % | 87.0 % | 13.0 % | 0 | 0.359 | 2.78 |
| `tick10k` | 10,000 | 10,000 | 0 | 2.80 % | 77.0 % | 23.0 % | 0 | 0.500 | 2.00 |
| `idle1k` | 1,000 | 1,000 | 0 | 0.62 % | 86.9 % | 13.1 % | 0 | 0.347 | 2.88 |
| `timer1k` | 5,000 | 1,000 | 4,000 | 5.43 % | 77.4 % | 22.6 % | 0 | 0.450 | 2.22 |
| `tickless` | 4,048 | 48 | 4,000 | 5.08 % | 77.7 % | 22.3 % | 3,612 | 0.450 | 2.22 |

- **Interrupts** are counted in the window. There are 4,000 deadline-timer
  interrupts per second for 4,252 releases. One interrupt handles every
  release that is due by the time its handler runs: releases due at the
  same instant (every `T100` release falls on a `T3000` release), and
  releases that come due while the handler is still running.
- **Time in handlers** runs from a handler's entry to its exit. It leaves
  out the port's entry and exit code and any task switch, so it is a lower
  bound on what an interrupt costs.
- **Idle** is the idle task looping (each pass no longer than twice the
  shortest), plus the time in `wait` less the handlers that ran during it.
  **Busy** is 100 % minus idle.
- **Host time** is the wall-clock time to simulate the 12.5 s run:

| Variant | Host time for 12.5 s |
| --- | ---: |
| `tick1k` | 4.49 s |
| `tick10k` | 6.25 s |
| `idle1k` | 4.34 s |
| `timer1k` | 5.62 s |
| `tickless` | 5.63 s |

## Release latency

Release time minus due time on the exact grid, in µs. No release in any
variant was early: every minimum is above zero.

### Minimum / mean / maximum

| Variant | T3000 | T1024 | T128 | T100 |
| --- | --- | --- | --- | --- |
| `tick1k` | 56.5 / 367.2 / 680.6 | 109.2 / 584.4 / 1080.1 | 140.4 / 590.3 / 1059.6 | 120.1 / 126.3 / 176.1 |
| `tick10k` | 8.8 / 42.4 / 79.2 | 10.4 / 68.1 / 140.0 | 41.3 / 97.3 / 161.8 | 41.7 / 47.1 / 112.8 |
| `idle1k` | 56.8 / 367.5 / 680.9 | 109.5 / 584.7 / 1080.3 | 140.7 / 590.6 / 1059.9 | 120.3 / 126.6 / 176.1 |
| `timer1k` | 20.8 / 22.4 / 40.1 | 20.7 / 28.0 / 75.2 | 56.5 / 67.2 / 105.7 | 59.9 / 65.1 / 131.6 |
| `tickless` | 21.3 / 31.3 / 53.4 | 21.4 / 38.7 / 85.5 | 57.3 / 81.0 / 122.5 | 68.4 / 73.9 / 142.4 |

### Standard deviation

| Variant | T3000 | T1024 | T128 | T100 |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 253.3 | 287.8 | 285.8 | 14.5 |
| `tick10k` | 27.2 | 32.4 | 32.6 | 15.8 |
| `idle1k` | 253.3 | 287.8 | 285.8 | 14.5 |
| `timer1k` | 2.9 | 14.8 | 18.3 | 16.4 |
| `tickless` | 3.7 | 16.4 | 21.7 | 16.8 |

### Spread (maximum minus minimum)

| Variant | T3000 | T1024 | T128 | T100 |
| --- | ---: | ---: | ---: | ---: |
| `tick1k` | 624.1 | 970.9 | 919.2 | 56.0 |
| `tick10k` | 70.4 | 129.6 | 120.5 | 71.1 |
| `idle1k` | 624.1 | 970.8 | 919.2 | 55.8 |
| `timer1k` | 19.3 | 54.5 | 49.2 | 71.7 |
| `tickless` | 32.1 | 64.1 | 65.2 | 74.0 |

`T100` is the only task whose period is a whole number of 1 ms ticks. At a
1 kHz tick it is the only task timed well, and with the deadline timer it
gains nothing: its spread comes from the higher-priority tasks running
ahead of it.

## Release periods

Time from one release of a task to the next, in µs (minimum / maximum).

| Variant | T3000 (333.3) | T1024 (976.6) | T128 (7812.5) | T100 (10000) |
| --- | --- | --- | --- | --- |
| `tick1k` | 21.5 / 957.4 | 21.7 / 1003.4 | 6997.8 / 8002.3 | 9944.0 / 10057.7 |
| `tick10k` | 296.2 / 403.8 | 865.3 / 1002.2 | 7767.0 / 7933.0 | 9928.9 / 10072.9 |
| `idle1k` | 21.5 / 957.4 | 21.7 / 1003.4 | 6997.7 / 8002.3 | 9944.6 / 10057.8 |
| `timer1k` | 314.0 / 352.7 | 922.2 / 1002.8 | 7763.3 / 7861.7 | 9928.2 / 10074.0 |
| `tickless` | 311.2 / 356.2 | 921.8 / 1006.8 | 7757.4 / 7867.6 | 9926.1 / 10076.3 |

At 1 kHz, `T3000` runs in bursts. Three releases come back to back in the
same tick (21.5 µs apart, the time one release takes), then nothing until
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

Every release of `T3000`, `T1024` and `T128` toggles its colour of the RGB
LED. The QEMU harness reports each change with its virtual time, which
measures from outside the firmware. Each edge's phase is taken against the
first edge plus n periods, over a 9.9 s window.

### Edge phase peak-to-peak, µs

| Variant | T3000 (blue) | T1024 (green) | T128 (red) |
| --- | ---: | ---: | ---: |
| `tick1k` | 624.0 | 969.4 | 916.6 |
| `tick10k` | 70.4 | 129.7 | 120.5 |
| `idle1k` | 624.0 | 969.3 | 916.6 |
| `timer1k` | 19.4 | 54.5 | 49.2 |
| `tickless` | 32.1 | 64.0 | 65.2 |

### Edge phase standard deviation, µs

| Variant | T3000 (blue) | T1024 (green) | T128 (red) |
| --- | ---: | ---: | ---: |
| `tick1k` | 253.3 | 287.5 | 285.6 |
| `tick10k` | 27.2 | 32.4 | 32.6 |
| `idle1k` | 253.3 | 287.5 | 285.6 |
| `timer1k` | 3.0 | 14.8 | 18.3 |
| `tickless` | 3.7 | 16.4 | 21.7 |

### Edges in the window

| Variant | T3000 | T1024 | T128 |
| --- | ---: | ---: | ---: |
| `tick1k` | 29,700 | 10,137 | 1,267 |
| `tick10k` | 29,700 | 10,138 | 1,267 |
| `idle1k` | 29,700 | 10,137 | 1,267 |
| `timer1k` | 29,700 | 10,138 | 1,267 |
| `tickless` | 29,700 | 10,138 | 1,267 |

The pin figures agree with the firmware's own latency figures to within a
fraction of a microsecond. The two measurements check each other.

## Raw counters

`bench_diag` at the end of each run. Counts are PIT counts (25 ns) summed
over the 10 s window. The epoch is in PIT counts since the time stamp
timer started.

| Variant | Epoch | Idle hook calls | Idle spinning | Idle in `wait` | In handlers |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tick1k` | 3,572 | 2,770,526 | 347,989,573 | 0 | 2,356,477 |
| `tick10k` | 3,572 | 2,548,381 | 308,189,717 | 0 | 11,206,491 |
| `idle1k` | 3,572 | 2,321,803 | 347,637,599 | 0 | 2,466,321 |
| `timer1k` | 3,700 | 2,494,819 | 309,698,500 | 0 | 21,736,010 |
| `tickless` | 3,700 | 36,200 | 12,984,175 | 297,817,218 | 20,331,220 |

The window is 400,000,000 counts long.

## Findings

1. **The deadline timer, not stopping the tick, is what times releases
   precisely.** `timer1k` keeps its 1 kHz tick and has the lowest jitter
   of all five: `T3000` 3 µs standard deviation, against 27 µs at 10 kHz
   and 253 µs at 1 kHz.
2. **A 1 kHz tick cannot time rates that are not multiples of 1 ms.**
   `T3000` releases in bursts of three per tick, up to two thirds of a
   tick late. `T1024` and `T128` drift up to one tick late. Half of all
   releases in `tick1k` (21,120 of 42,520) came more than a period late.
3. **A faster tick buys precision with overhead.** `tick10k` misses
   nothing, but its 10,000 interrupts per second raise CPU use from 13 %
   to 23 %. That is as much as the deadline timer costs, with ten times
   the deadline timer's jitter.
4. **The deadline timer is not free.** It takes one interrupt per release,
   4,000 per second here instead of 1,000 ticks. Time in handlers goes
   from 0.6 % to 5 % with unoptimised code.
5. **Tickless idle does nothing for this workload.** In `idle1k` some task
   is always due within one tick, so the kernel never has the two idle
   ticks it needs before it sleeps. Its results match `tick1k`.
6. **Stopping the tick costs wake-up latency.** `tickless` takes 95 % fewer
   tick interrupts than `timer1k` (48 per second, against 1,000) and sleeps
   3,612 times a second. Every wake-up goes through the sleep exit (tick
   step, tick restart) before the task runs. That adds about 9 µs to the
   mean latency (`T3000`: 31.3 against 22.4 µs) and a little jitter. Total
   CPU use is unchanged (22.3 % against 22.6 %).
7. **Sleeping did not make the simulation faster.** QEMU runs the spinning
   idle loop cheaply, and interrupts cost the most. `tick1k` simulates
   fastest (2.78 virtual seconds per host second), and `tickless` is no
   faster than `timer1k` (2.22 each).

## The claims for a fully tickless kernel

How this benchmark bears on the usual arguments for a fully tickless
FreeRTOS on the MPC5744P.

| Claim | What TickBench shows |
| --- | --- |
| Removing the periodic tick makes timing more deterministic | The deadline timer gives the determinism, and works with the tick running (`timer1k`). Stopping the tick then added about 9 µs of mean latency and some jitter (`tickless`). |
| Recovered CPU bandwidth | The 1 kHz tick costs about 0.6 % in handlers. Hardware-timed releases cost more (5 %), because each release gets its own interrupt. CPU use rose from 13 % to 22 %. |
| Arbitrary task rates | Confirmed: 128, 1024 and 3000 Hz run with no missed release and microsecond jitter. That comes from the deadline timer, which a ticking kernel can use as well. |
| Tickless idle saves interrupts | Only when tasks leave two whole ticks idle. With tasks faster than the tick, standard tickless idle never sleeps (`idle1k`). |
| Faster SIL simulation | Not here. Sleeping in `wait` did not beat a spinning idle loop in QEMU's TCG with 4,000 interrupts per second. It can help a workload with long idle gaps. |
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

1. `make flash VARIANT=<variant>`
2. Run for at least 11 s, halt the core, and dump `bench_diag` (256 bytes,
   for example `x/64xw &bench_diag` in GDB).
3. Decode the dump with `decode_diag()` in `tools/bench_sil.py`.
4. Record PC11, PC12 and PC13 with a logic analyser at 1 MHz or faster for
   the pin timing.

| Variant | Interrupts/s | Busy | T3000 latency mean / max | T3000 pin p2p | Missed | Date, board, commit |
| --- | ---: | ---: | --- | ---: | ---: | --- |
| `tick1k` | | | | | | |
| `tick10k` | | | | | | |
| `idle1k` | | | | | | |
| `timer1k` | | | | | | |
| `tickless` | | | | | | |

## Reproducing

From `examples/basics/TickBench`:

```bash
make bench QEMU_SRC=/path/to/qemu-powerpc-e200-eabi
```

That builds the five variants into `bench/`, runs each in QEMU and writes
`bench/results.json` and `bench/results.md`. QEMU runs in lockstep, so the
same build gives the same figures.

```bash
make sil-test QEMU_SRC=/path/to/qemu-powerpc-e200-eabi
```

runs the 36 checks behind these figures.
