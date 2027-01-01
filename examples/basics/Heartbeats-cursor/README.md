# Heartbeats

A FreeRTOS demonstration for the DEVKIT-MPC5744P. Eight tasks are created
with `xTaskCreateStatic()`. Four of them publish unsigned counters on
FlexCAN_0. Three of them blink the RGB LED. The eighth task is the only
code that writes a transmit mailbox.

| Message | ID | DLC | Period | Counter |
| --- | --- | --- | --- | --- |
| Heartbeat_U32_Inc | 0x101 | 4 | 10 ms | `uint32_t` from 0, increment |
| Heartbeat_U16_Inc | 0x102 | 2 | 100 ms | `uint16_t` from 0, increment |
| Heartbeat_U8_Inc | 0x104 | 1 | 1000 ms | `uint8_t` from 0, increment |
| Heartbeat_U8_Dec | 0x105 | 1 | 2000 ms | `uint8_t` from 255, decrement |

The payload is big-endian. `Heartbeats-cursor.dbc` decodes it in Wireshark,
SavvyCAN, cantools, or MATLAB Vehicle Network Toolbox.

| LED | Pad | Wave | Toggle |
| --- | --- | --- | --- |
| Red | PC11 | 1 Hz | 500 ms |
| Green | PC12 | 2 Hz | 250 ms |
| Blue | PC13 | 4 Hz | 125 ms |

The pads are active low (schematic SCH-29333 sheet 9). PA0, PA1 and PA2
follow red, green and blue so a logic analyzer can see the same edges on
the headers.

The tick is 1 kHz from PIT_0 channel 0. Periodic tasks wait with
`xTaskDelayUntil()` from tick 0. PIT_0 channel 1 is a 40 MHz stamp for
jitter numbers. It does not schedule anything.

## Build

From this directory:

```text
make
make TOOLCHAIN=gcc
make clean
make flash
```

`make` uses the LLVM e200 toolchain. Run `make clean` before switching
toolchains. CMake:

```text
cmake -B build-llvm && cmake --build build-llvm
cmake -B build-gcc -DTOOLCHAIN=gcc && cmake --build build-gcc
```

The link writes `Heartbeats-cursor.map`. The build then refuses the ELF if
`malloc`, `calloc`, `realloc`, `free`, `pvPortMalloc`, or `vPortFree` is in
it, and it prints a static RAM report. There is no FreeRTOS heap file.

Host checks of the codec and the DBC:

```text
make host-test
```

On the emulator e200-rs, with `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs), in `PATH`
or named by `E200_SIM`:

```text
make sil-test
```

## Board

FlexCAN_0 is on PB0 (TX) and PB1 (RX), J6-15/J6-16 and J6-13/J6-14 on
Rev E1. Those nets go through the PowerSBC transceiver. Rev E needs 12 V
at the barrel jack or the frames never leave the board. Bring the bus up
at 500 kbit/s with termination and a node that acknowledges:

```text
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
timeout 60s candump -L can0 > heartbeats.log
cantools decode Heartbeats-cursor.dbc heartbeats.log
```

Rev B uses a separate transceiver on the same FlexCAN_0 pads. This
repository has no Rev B standby pin to drive. The startup code already
disables SWT0. The FCCU is left at reset. The checker core is not started.

Physical results stay an open gate until they are recorded in
`docs/verification.md`.

## Layout

```text
include/heartbeat_config.h   periods, priorities, identifiers
include/heartbeats.h         frames, counters, diagnostics
include/FreeRTOSConfig.h     static allocation, 1 kHz, 8 priorities
src/main.c                   boot order and task creation
src/led_tasks.c              RGB tasks
src/heartbeat_tasks.c        four producers
src/heartbeat_codec.c        big-endian store and unsigned step
src/can_tx_task.c            queue owner
src/flexcan0.c               FlexCAN_0 mailboxes and interrupts
src/heartbeat_diag.c         release, latency and stack marks
Heartbeats-cursor.dbc        decode database
```

Requirements are in `docs/requirements.md`.
