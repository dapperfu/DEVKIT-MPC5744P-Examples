# Heartbeats verification

The physical board gate is open. No board log has been pasted below. The
host checks and the runs on e200-rs are the evidence collected with this tree.

## Gates

| Gate | Command | Result |
| --- | --- | --- |
| Host codec and DBC | `make host-test` | Pass. Unsigned wrap at 255, 0, 65535 and 4294967295, including the count one before each boundary. cantools decodes `Heartbeats-cursor.dbc` to the same integers. |
| Static allocation and RAM | `make` and `make TOOLCHAIN=gcc` | Pass. Both images link. Neither ELF contains `malloc`, `calloc`, `realloc`, `free`, `pvPortMalloc`, `vPortFree` or `ucHeap`. The startup stack in the map is `0x1000` (4096) bytes. |
| SIL on e200-rs | `make sil-test` | Pass, 6 tests, guest tick as the time base. |
| DEVKIT-MPC5744P | Procedure below | Open. Do not treat this file as a board result. |

`make sil-test` needs `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs), in `PATH`
or named by `E200_SIM`.
It takes about five minutes and uses virtual time only. The acceptance window is guest ticks `(0, 60000]`.

## Results on e200-rs

Stopped with `heartbeat_diag.tick` in `[60000, 60010)`.

| Check | Expected | Observed |
| --- | --- | --- |
| 0x101 frames | 6000, DLC 4, counter 0, 1, 2, … | Match. No other identifier. |
| 0x102 frames | 600, DLC 2 | Match |
| 0x104 frames | 60, DLC 1 | Match |
| 0x105 frames | 30, DLC 1, from 255 downward | Match |
| Total | 6690 | Match |
| Missed releases, queue drops, aborts | 0 | Match |
| Release phase | within 1 tick | Match |
| Stack free words | at least 64 of 256 | Match |
| Rollover ELF | counters start at 4294967294, 65534, 254 and 1, then wrap | Match |
| CAN fault | LEDs keep releasing and the abort count rises | Match. e200-rs acknowledges every frame, so the test lets another node fill the bus with identifier 0: no frame of the program gets through. |

The first release of a period-P task is tick P, so the half-open window
holds 6000, 600, 60 and 30 frames.

PC11, PC12 and PC13 and their copies on PA0, PA1 and PA2 were recorded at the
pins over the whole run. Every edge belongs to a release of its task.

The first 60 s run on e200-rs found an error in `src/flexcan0.c`, since fixed.
`find_free_mb()` took a mailbox whose transmit interrupt was still pending, and
the new frame cleared its flag. Two of 6690 frames were sent but not counted,
and each time `tx_sem` lost a token for good. After four of them every send
would have timed out.

The stack depths in `include/heartbeat_config.h` stay at the port minimum of
256 words.

## What each column measures

These are different events. A frame can be released and never appear on the
wire.

| Column | Where it is recorded | 60 s criterion |
| --- | --- | --- |
| Task release | `heartbeat_diag.task[].releases`, after `xTaskDelayUntil` | 6000, 600, 60, 30, and LED edges 120, 240, 480. A false return increments `missed`. |
| GPIO write | `SIUL2.GPDO` for PC11, PC12, PC13, copied to PA0, PA1, PA2. `last_level` is the pad after the toggle. | Active low, 50 percent. Even release count reads as off (1). |
| Mailbox submission | `heartbeat_diag.msg[].submitted` and `latency_*`, from queue time to the `CS` write | On a healthy bus, submitted equals released. Latency is PIT counts, not wire time. |
| On-wire arbitration | `candump` order. `CTRL1[LBUF]` is 0, so the lowest identifier wins when mailboxes are both ready. | 6690 frames, no gap, DLC and big-endian counter per `Heartbeats-cursor.dbc`. |

One tick is 1 ms (`configTICK_RATE_HZ` 1000). That is the resolution of the
1 ms release target. Sub-tick intervals come from PIT_0 channel 1, which
free-runs at the 40 MHz PBRIDGE clock and does not interrupt. A 10 ms
period is 400000 PIT counts. Channel 0 remains the FreeRTOS tick.

## Board procedure

Rev E needs 12 V at the barrel jack. FlexCAN_0 TX is PB0 (Rev E1 J6-15 /
J6-16) and RX is PB1 (J6-13 / J6-14), through the PowerSBC. The bus needs
termination and a second node that acknowledges. This repository has no
Rev B standby GPIO. Both revisions use FlexCAN_0.

```text
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
timeout 60s candump -L can0 > heartbeats.log
cantools decode Heartbeats-cursor.dbc heartbeats.log
```

`timeout` ends the capture. The first 0x101 frame is at 10 ms, not at
power-up, because every periodic task waits for its first period.

On a healthy bus the log should contain 6000, 600, 60 and 30 frames of
0x101, 0x102, 0x104 and 0x105, 6690 in total, with no other identifier, no
wrong DLC, and no gap in the counter. The LED edges in the same window are
120 red, 240 green and 480 blue.

With the acknowledging node removed, the RGB LED must keep blinking. The
abort count is `heartbeat_diag.msg[].aborted`, read with a debugger. Do not
expect the counters to keep appearing on the wire.

Paste the log summary and the scope or logic-analyzer notes under the next
heading. Until that section has numbers from a board, HB-ACC-004 is open.

## Board log

Not run.
