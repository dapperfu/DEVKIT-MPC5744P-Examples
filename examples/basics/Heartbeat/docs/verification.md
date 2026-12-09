# Heartbeat verification

How each requirement of [requirements.md](requirements.md) is verified, the
results measured in QEMU, and the procedure for the board. **Physical
verification is an open gate (HB-ACC-004):** no measurement on a board is
recorded yet.

## How to run

```bash
make
```

```bash
make unit-test
```

```bash
make dbc-test
```

```bash
make sil-test QEMU_SRC=/path/to/qemu-powerpc-e200-eabi
```

`make sil-test` needs the e200 fork of QEMU (`qemu-system-ppc` with the
`devkit-mpc5744p` machine, found on `PATH` or in `/opt/e200-toolchain/bin`,
or `QEMU=`). It also needs that fork's source tree for `scripts/e200_sil.py`
and `plans/devkit-mpc5744p-nets.tsv`. The tests run in their own user and
network namespace (`unshare -Urn`) with a `vcan0` interface: no root, no
`sudo`. `HB_WINDOW_S=N` shortens the 60 s acceptance window.

A SIL run writes `tests/build/sil_report.json`, which holds every measurement
below, and `tests/build/stack_hwm.json`. After it, `make ram-report` shows the
measured stack marks.

## What a SIL run measures, and how

| Quantity | Source | Resolution | Clock |
| --- | --- | --- | --- |
| Task release timing | the firmware's own time stamps, PIT_0 channel 1, kept in `heartbeat_diag` and read with QMP `pmemsave` | 25 ns | virtual (`-icount shift=4`) |
| Release to mailbox write ("submission") | the same time stamps, in `CanTxTask` | 25 ns | virtual |
| GPIO (LED) transitions | harness OBSERVE events of `led:D7-red/green/blue` | 1 ns | virtual |
| CAN frames on the bus | `vcan0`, stamped with the end of the lockstep quantum they were read in | 1 ms (one quantum) | virtual |

These four are kept apart. The QEMU FlexCAN model puts a frame on the bus as
soon as its mailbox is written: it has no arbitration and no bit time. So a
SIL CAN stamp is the submission time rounded to the quantum. It says nothing
about bus latency. On the board, `candump` times are physical bus and host
receive times, and they include arbitration and transmission. Neither is
RTOS jitter, and the analysis reports them separately.

## Results in QEMU

From a 60 s window. QEMU is the e200 fork with the `devkit-mpc5744p` machine,
strict lockstep, `-icount shift=4` (16 ns per instruction) and the LLVM build
of commit `07de08e`. All 29 SIL tests pass in about 15 s of host time.

### CAN (HB-ACC-001)

| Check | Expected | Measured |
| --- | --- | --- |
| 0x101 frames in 60 s | 6000 | 6000 |
| 0x102 frames in 60 s | 600 | 600 |
| 0x104 frames in 60 s | 60 | 60 |
| 0x105 frames in 60 s | 30 | 30 |
| Total | 6690 | 6690 |
| Unexpected identifiers / invalid DLC | 0 / 0 | 0 / 0 |
| Counter discontinuities | 0 | 0 |
| Queue overflows / aborted frames / mailbox timeouts | 0 / 0 / 0 | 0 / 0 / 0 |
| Missed releases (all tasks) | 0 | 0 |
| Frame period at 1 ms quantum resolution | 10/100/1000/2000 ms | every gap exact, no drift |

### Task release timing (HB-ACC-003, HB-TIM-002)

The period is the time between two releases. The phase is a release against
the ideal grid of its first release, so it is the cumulative error. Values
are in µs.

| Task | Releases | Period min | Period max | Period std | Period p2p | Phase min | Phase max |
| --- | --- | --- | --- | --- | --- | --- | --- |
| HeartbeatU32Task (10 ms) | 6300 | 9990.7 | 10009.3 | 1.8 | 18.6 | -7.8 | 1.5 |
| HeartbeatU16Task (100 ms) | 630 | 99992.2 | 100007.9 | 3.8 | 15.7 | -4.9 | 2.9 |
| HeartbeatU8IncTask (1 s) | 63 | 999958.4 | 1000041.3 | 40.7 | 82.9 | 0.0 | 47.8 |
| HeartbeatU8DecTask (2 s) | 32 | 1999969.6 | 2000000.1 | 5.4 | 30.5 | -31.0 | 0.0 |
| LedRedTask (500 ms) | 126 | 499982.4 | 500003.3 | 2.9 | 20.9 | -17.7 | 0.0 |
| LedGreenTask (250 ms) | 252 | 249934.0 | 250066.0 | 63.9 | 132.0 | -60.4 | 5.6 |
| LedBlueTask (125 ms) | 504 | 124870.7 | 125129.3 | 100.5 | 258.7 | -103.9 | 25.4 |

The mean period of every task is nominal within 1 µs. The phase stays
bounded, so releases do not drift. The jitter is the order in which tasks
released on the same tick run. It is largest for blue, because on some
ticks blue runs after the producers, `CanTxTask`, green and red. The worst
case, 130 µs, is well inside the 1 ms target. These are virtual times at
16 ns per instruction, about 2.6 times slower than the 160 MHz core, so
the board should show less.

Release to mailbox write: min 17.7 µs, mean 19.6 µs, max 19.8 µs, over
7025 frames.

### RGB LED (HB-ACC-002)

| Measurement | Red | Green | Blue |
| --- | --- | --- | --- |
| Frequency | 1.000 Hz | 2.000 Hz | 4.000 Hz |
| Cycles in 60 s | 60 | 120 | 240 |
| Edges in 60 s | 120 | 240 | 480 |
| Duty (mean) | 50.00 % | 49.99 % | 49.96 % |
| Half period std | 2.4 µs | 63.9 µs | 100.5 µs |
| Half period p2p | 6.4 µs | 131.7 µs | 258.3 µs |
| Cumulative phase, worst | -3.3 µs | -66.0 µs | -129.4 µs |
| Polarity | lit = PC11 low | lit = PC12 low | lit = PC13 low |
| State before the first release | off | off | off |

### Stacks (HB-MEM-006)

High-water marks in words, from the idle hook's measurements over the run.

| Task | Stack | Used max | Free min |
| --- | --- | --- | --- |
| CanTxTask | 256 | 76 | 180 |
| HeartbeatU32Task | 192 | 100 | 92 |
| HeartbeatU16Task | 192 | 97 | 95 |
| HeartbeatU8IncTask | 192 | 98 | 94 |
| HeartbeatU8DecTask | 192 | 99 | 93 |
| LedRedTask | 160 | 79 | 81 |
| LedGreenTask | 160 | 78 | 82 |
| LedBlueTask | 160 | 77 | 83 |
| idle | 128 | 76 | 52 |

Every stack keeps at least 40 % free at -O0. Interrupt handlers run on the
4 KiB start-up stack, not on these. The tests require at least a quarter
free. `make ram-report` gives the whole static RAM budget: 8504 bytes of the
384 KiB SRAM, plus the 4 KiB start-up stack in the core's local data RAM.
That includes every byte of the nine stacks and TCBs, the queue, the
semaphore and the kernel variables. There is no heap.

## Traceability

| Requirement | Verified by | Status |
| --- | --- | --- |
| HB-SYS-001 | SIL: the same ELF in QEMU; `test_deterministic_startup` | SIL pass; board open |
| HB-SYS-002 | `make` and `make TOOLCHAIN=gcc` build; CMake build | pass |
| HB-SYS-003, HB-SYS-004 | inspection of `src/main.c` | done |
| HB-CAN-001 | `test_identifiers_and_lengths`; bit rate on the board only | SIL pass; board open |
| HB-CAN-002 .. HB-CAN-005 | `test_serialization.c`, `test_counter_sequence`, `test_frame_period_at_quantum_resolution` | pass |
| HB-CAN-006 | `test_serialization.c` (little-endian host), `test_dbc.py` | pass |
| HB-CAN-007 | `test_serialization.c`; LBUF = 0 by inspection | pass |
| HB-CAN-008 | `test_frame_counts_in_window` | pass |
| HB-CNT-001 .. HB-CNT-003 | `test_counters.c`, `test_counter_sequence`, `test_rollover_every_width`, `test_reset_restarts_counters` | pass |
| HB-CNT-004 | `test_bus_lost_and_back` | pass |
| HB-LED-001 .. HB-LED-003 | `test_edges_and_cycles`, `test_half_periods_and_duty` | pass |
| HB-LED-004 | `test_all_off_before_start_and_active_low`, `test_first_edge_is_on` | pass |
| HB-LED-005 | `test_bus_lost_and_back`, `test_transceiver_unpowered`, `test_led_phases_aligned` | pass |
| HB-LED-006 | inspection: no FlexPWM or eTimer set-up | done |
| HB-RTOS-001 .. HB-RTOS-006 | `test_config_is_static_only`, `test_release_timing`, `test_diagnostics_healthy` | pass |
| HB-MEM-001 .. HB-MEM-004 | build check (`Heartbeat.static-ok`), `test_no_allocator_linked`, `test_config_is_static_only` | pass |
| HB-MEM-005, HB-MEM-006 | `make ram-report`, `test_stack_high_water` | pass |
| HB-TX-001 .. HB-TX-003, HB-TX-005 | `test_diagnostics_healthy`; inspection | pass |
| HB-TX-004 | board only, see the fault test below | **open** |
| HB-TIM-001 .. HB-TIM-003 | `test_release_timing` | pass |
| HB-DBC-001 | `test_dbc.py` | pass |
| HB-BRD-001 | Rev. E in QEMU (Rev. E1 netlist); `make BOARD_REV=B` builds | Rev. E SIL pass; both revisions open on a board |
| HB-ACC-001 .. HB-ACC-003 | SIL, above | SIL pass; board open |
| HB-ACC-004 | this document | **open** |

### What QEMU cannot show

- **No ACK, error frames and bus-off.** The QEMU FlexCAN model has no
  error states. A frame goes on the bus when it is written, or, while its
  pads are not muxed to CAN, stays in its mailbox. A harness cannot change
  that at run time. Taking 12 V away (`ext-12v=off`) disconnects the bus,
  but the model still completes the frames. So the mailbox timeout and
  take-back (HB-TX-004), the error interrupt and the bus-off count are
  verified on the board only. The SIL fault tests cover what the model
  has: no transceiver supply (`test_transceiver_unpowered`) and a bus that
  goes away and comes back (`test_bus_lost_and_back`).
- **Bus timing.** Arbitration and bit times are not modelled.
- **The SBC.** Its CAN mode and watchdog are not modelled.

## Physical hardware procedure

Fill in the result table at the end and commit it with the capture.

### Setup

1. DEVKIT-MPC5744P Rev. E1 with J174 as delivered (FlexCAN_0 to the SBC
   transceiver), and 12 V at the barrel jack. Without 12 V the transceiver
   has no supply. For Rev. B, build with `make clean && make BOARD_REV=B`.
2. A Linux host with a SocketCAN adapter (for example a PEAK or Kvaser USB
   interface) that acknowledges frames, which is any active, non-listen-only
   interface.
3. Wire CAN_H and CAN_L from the board's CAN connector (SCH-29333 sheet 11)
   to the adapter. With power off, measure about 60 ohm between CAN_H and
   CAN_L: 120 ohm at each end. Add a terminator if you measure 120 ohm.
4. Program the board: `make flash`.

### CAN capture

```bash
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
```

Reset the board, then capture for 65 s, which gives start-up plus the 60 s
window:

```bash
timeout 65s candump -L can0 > heartbeats.log
```

```bash
venv_Heartbeat/bin/python tools/analyze_candump.py heartbeats.log --json heartbeats.json
```

It checks the counts (6000, 600, 60, 30, total 6690), identifiers, DLCs and
counter continuity in the same aligned half-open window as the SIL tests.
It also reports each message's period statistics from the host receive
times. Those are physical CAN timing (arbitration, transmission, adapter
and host latency), not RTOS jitter. `ip -details -statistics link show
can0` must show no bus errors.

Expected `candump` lines:

```
(1733750000.000210) can0 101#00000000
(1733750000.000250) can0 102#0000
(1733750000.000290) can0 104#00
(1733750000.000330) can0 105#FF
(1733750000.010210) can0 101#00000001
```

### LED timing

Probe the three cathodes of D7 (the pad side of the 270 ohm resistors,
sheet 9) with a logic analyser at 1 MHz or faster, for 60 s. Expect 120,
240 and 480 edges, 1, 2 and 4 Hz, 50 % duty. A colour is lit while its
line is low. Report the half-period minimum, maximum, mean, standard
deviation and peak-to-peak, and the cumulative phase of the last edge
against the first.

### Release timing on the board

Halt the core with the debugger after at least 60 s and read
`heartbeat_diag`, for example with `x/108xw &heartbeat_diag` in GDB or
LLDB. The layout is in `include/heartbeats.h` and the decoder is
`decode_diag()` in `tests/sil.py`. Check that `missed` is 0 and that
`period_min`/`period_max` lie within ±40000 counts (1 ms) of nominal for
every task. Also check `overflow`, `aborted`, `tx_timeouts`,
`can_error_irqs` and `can_bus_off`, which should all be 0, and the stack
marks.

### CAN fault injection (HB-TX-004, HB-LED-005, HB-CNT-004)

1. While capturing, disconnect the adapter (or take `can0` down) for 10 s,
   then reconnect it.
2. During the outage: the LEDs keep blinking at their rates, and
   `heartbeat_diag.tx_timeouts` and `msg[*].aborted` rise. `can_error_irqs`
   counts the outage once and `CAN_ECR` shows the transmit error counter.
3. After the outage: frames resume, and each counter has jumped by the
   number of releases it missed. The capture shows one discontinuity per
   message, of about 1000, 100, 10 and 5 for a 10 s outage. No task shows
   a missed release.

### Results (open)

| Check | Expected | Measured | Date, board, commit |
| --- | --- | --- | --- |
| Frames 0x101/0x102/0x104/0x105 in 60 s | 6000/600/60/30 | | |
| Total frames | 6690 | | |
| Unexpected IDs / invalid DLC / discontinuities | 0 / 0 / 0 | | |
| CAN period std, 0x101 | | | |
| LED frequencies | 1 / 2 / 4 Hz | | |
| LED duty | 50 % | | |
| LED edges per minute | 120 / 240 / 480 | | |
| Missed releases, overflows | 0, 0 | | |
| Release jitter, worst task | < 1 ms | | |
| Stack free minimum, worst task | > 25 % | | |
| Fault: LEDs during outage | unchanged | | |
| Fault: aborted / tx_timeouts rise, resume after | yes | | |
| Rev. B board | as above | | |
