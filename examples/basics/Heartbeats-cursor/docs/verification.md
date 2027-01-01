# Heartbeats verification

The physical board gate is open. No board log has been pasted below. The
host checks and the QEMU run are the evidence collected with this tree.

## Gates

| Gate | Command | Result |
| --- | --- | --- |
| Host codec and DBC | `make host-test` | Pass. Unsigned wrap at 255, 0, 65535 and 4294967295, including the count one before each boundary. cantools decodes `Heartbeats-cursor.dbc` to the same integers. |
| Static allocation and RAM | `make` and `make TOOLCHAIN=gcc` | Pass. Both images link. Neither ELF contains `malloc`, `calloc`, `realloc`, `free`, `pvPortMalloc`, `vPortFree` or `ucHeap`. The startup stack in the map is `0x1000` (4096) bytes. |
| QEMU SIL | `make qemu-test` | Pass, 6 tests, guest tick as the time base. |
| DEVKIT-MPC5744P | Procedure below | Open. Do not treat this file as a board result. |

`make qemu-test` uses `unshare -Urn`, `vcan0`, and
`qemu-system-ppc -M devkit-mpc5744p`. Wall-clock `time.time()` is only a
hang timeout. The acceptance window is guest ticks `(0, 60000]`.

## QEMU results

Stopped with `heartbeat_diag.tick` in `[60000, 60010)`.

| Check | Expected | Observed |
| --- | --- | --- |
| 0x101 frames | 6000, DLC 4, counter 0, 1, 2, … | Match. No other identifier. |
| 0x102 frames | 600, DLC 2 | Match |
| 0x104 frames | 60, DLC 1 | Match |
| 0x105 frames | 30, DLC 1, from 255 downward | Match |
| Total | 6690 | Match |
| Missed releases, queue drops, aborts | 0 | Match |
| Release phase before the final single-step | within 1 tick | Match |
| Stack free words | at least 64 of 256 | Match |
| Rollover ELF | counters start at 4294967294, 65534, 254 and 1, then wrap | Match |
| CAN fault | LEDs keep releasing and the abort count rises | Match. With no peer the model still completes a transmit, so the test also clears INTC PSR[522], clears `IMASK1`, and sets `MCR[FRZ,HALT]`. |

The first release of a period-P task is tick P, so the half-open window
holds 6000, 600, 60 and 30 frames.

SIUL2.GPDO at `0xFFFC132B`, `0xFFFC132C` and `0xFFFC132D` returned the
active-low level implied by each colour's release count (off is 1, and an
even release count is off). The run that passed compared 85 samples. Pin
duty on a scope is still part of the board procedure. `docs/simulator.html`
says the machine does not model pins; these three addresses did follow the
latch in this QEMU.

A separate stop at guest tick 4002, before the 60 s pauses, left these
unused stack words: U32 144, U16 147, U8 inc 147, U8 dec 146, red 172,
green 173, blue 174, CAN TX 185, idle 181. Used words plus a 64-word margin
are still below the port minimum of 256, so every depth in
`include/heartbeat_config.h` stays 256.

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
