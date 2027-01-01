# Heartbeat

DEVKIT-MPC5744P: four CAN heartbeat counters on FlexCAN_0 and the three
colours of the RGB LED, from eight statically allocated FreeRTOS tasks. One
image runs on the board and, unchanged, on the emulator e200-rs.

- Requirements: [docs/requirements.md](docs/requirements.md)
- Verification, measured results and the hardware procedure:
  [docs/verification.md](docs/verification.md)
- CAN database: [Heartbeat.dbc](Heartbeat.dbc)

## What it does

| Message | ID | DLC | Counter | Period | Starts at |
| --- | --- | --- | --- | --- | --- |
| `Heartbeat_U32_Inc` | 0x101 | 4 | `uint32_t` +1 | 10 ms | 0 |
| `Heartbeat_U16_Inc` | 0x102 | 2 | `uint16_t` +1 | 100 ms | 0 |
| `Heartbeat_U8_Inc` | 0x104 | 1 | `uint8_t` +1 | 1000 ms | 0 |
| `Heartbeat_U8_Dec` | 0x105 | 1 | `uint8_t` -1 | 2000 ms | 255 |

FlexCAN_0 (PB0 TX, PB1 RX), 500 kbit/s, classical CAN, standard
identifiers, payload most significant byte first. A faster message has a
lower identifier and so wins arbitration. Each frame carries the counter's
value before it advances; the counters wrap modulo their width. Together
the messages average 111.5 frames/s: 6690 per minute.

| LED | Pad | Blinks at | Toggles every |
| --- | --- | --- | --- |
| Red | PC11 | 1 Hz | 500 ms |
| Green | PC12 | 2 Hz | 250 ms |
| Blue | PC13 | 4 Hz | 125 ms |

D7 is active low (SCH-29333 Rev. E1 sheet 9). The colours mix: the LED
goes through every combination of red, green and blue each second.

The red LED on by itself, not blinking, means the firmware stopped in
`fatal()`: a stack overflow or a failed `configASSERT`.

## Tasks

| Task | Period | Priority | Stack (words) |
| --- | --- | --- | --- |
| `CanTxTask` | event | 6 | 256 |
| `HeartbeatU32Task` | 10 ms | 5 | 192 |
| `HeartbeatU16Task` | 100 ms | 4 | 192 |
| `LedBlueTask` | 125 ms | 3 | 160 |
| `LedGreenTask` | 250 ms | 3 | 160 |
| `LedRedTask` | 500 ms | 3 | 160 |
| `HeartbeatU8IncTask` | 1000 ms | 2 | 192 |
| `HeartbeatU8DecTask` | 2000 ms | 2 | 192 |
| idle | - | 0 | 128 |

Every periodic task waits with `xTaskDelayUntil()` on a grid that starts at
tick 0, so releases do not drift. The producers put their frames into a
static queue without waiting. `CanTxTask` is the only writer of the
transmit mailboxes (MB0 to MB3). It blocks on the queue, then on a
counting semaphore of free mailboxes that the transmit-complete interrupt
(vector 522) gives back. When no mailbox frees within 20 ms (no ACK on the
bus), it takes the pending mailboxes back and carries on. The LED tasks
share nothing with the CAN path.

## Memory

Static only: `configSUPPORT_DYNAMIC_ALLOCATION` 0, `configTOTAL_HEAP_SIZE`
0, no `heap_*.c`. The build fails if `malloc`, `calloc`, `realloc`, `free`,
`pvPortMalloc` or `vPortFree` is in the image, and writes `Heartbeat.ram.txt`,
a report of every task's stack and TCB, the queue, the kernel variables and
the RAM left. `make ram-report` prints it, with the measured stack
high-water marks once `make sil-test` has run.

## Diagnostics

`heartbeat_diag` (`include/heartbeats.h`) is a record of 32-bit words in
RAM. A debugger, QMP or the tests read it. Per task it holds the releases,
missed deadlines, period min/max/deviation and phase error, all from PIT_0
channel 1 (25 ns), plus the stack high-water mark. Per message it holds
the frames queued, dropped on overflow, sent and aborted. It also holds
the queue high-water mark, the CAN error and bus-off counts with the last
`CAN_ECR`, and the latency from a release to the mailbox write.

## Build

```bash
make
```

| Command | Does |
| --- | --- |
| `make` | clang (LLVM in `/opt/e200-toolchain`, or `LLVM_TOOLCHAIN_DIR=`) |
| `make TOOLCHAIN=gcc` | NXP GCC (`make clean` when switching) |
| `make BOARD_REV=B` | CAN for a Rev. B board (`make clean` first) |
| `make flash` | Program the board with opensda |
| `make unit-test` | Host tests of the counters and serialisation |
| `make dbc-test` | The DBC against the firmware's encoding (cantools) |
| `make tool-test` | The candump analysis of the hardware procedure |
| `make sil-test` | SIL tests on e200-rs, with `e200-sim` in `PATH` or `E200_SIM=` |
| `make check` | All of the above, and mypy |

CMake: `cmake -B build-llvm && cmake --build build-llvm`
(`-DTOOLCHAIN=gcc`, `-DBOARD_REV=B`).

The Python tests use the virtual environment `venv_Heartbeat`, which the
Makefile creates from `requirements.txt`.

## Reused code

Nothing below is copied. The Makefile and CMakeLists.txt build these from
`../Hello_World_FreeRTOS`: the FreeRTOS V11.2.0 kernel (`tasks.c`,
`queue.c`, `list.c`), its MPC5744P port, the board headers (`MPC5744P.h`
and others), and `Vector.c`, `flashrchw.c`, `MPC57xx__Interrupt_Init.c`
and `mode_entry.c`. This project has its own `include/FreeRTOSConfig.h`,
which is found first. It also has its own INTC vector table, because that
table is constant data and needs the FlexCAN_0 handlers. The start-up
code and linker script are those of `platform/MPC5744P/`.

## Board

- Rev. E/E1 (default): FlexCAN_0 reaches the CAN transceiver of the
  MC33FS6522 SBC through J174 (fitted as delivered). The SBC is powered
  only from the 12 V barrel jack. Without 12 V no frame gets onto the bus.
  The SBC is not configured over SPI.
- Rev. B: `make BOARD_REV=B`, for the board's separate transceiver.
- Another CAN node that acknowledges, and 120 ohm termination at both ends
  of the bus, are needed. See the hardware procedure in
  [docs/verification.md](docs/verification.md).

```bash
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
candump -L can0
```

Test HW: DEVKIT-MPC5744P. Fsys: 160 MHz PLL from the 40 MHz crystal.
Target: flash.
