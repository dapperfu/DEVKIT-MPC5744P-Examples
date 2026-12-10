# SIL report: Heartbeats-cursor

**Result: PASS.** The four CAN heartbeats arrive on vcan0 with their periods and counters, and the RGB LED and PA0-PA2 blink.

## Image

- Flash file: `Heartbeats-cursor.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: FlexCAN_0 on `canbus0`, bridged to the host SocketCAN interface `vcan0`
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| PIT_0 | FreeRTOS tick | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| FlexCAN_0 | CAN on the board transceiver (vcan0) | modelled | pass |
| SIUL2 | RGB LED, PA0-PA2 | modelled | pass |

## Stimulus

| Virtual time | Stimulus |
| --- | --- |
| 0 ms | potentiometer RV1 at 0 (`part:RV1`) |
| 1000 ms | SW1 pressed (`part:SW1` = 1) |
| 1200 ms | SW1 released |
| 1400 ms | SW2 pressed |
| 1600 ms | SW2 released |
| 1800 ms | potentiometer at 4095 |
| 2000 ms | CAN frame 0x123 `01 02 03 04 05 06 07 08` on vcan0 (CAN examples only) |
| 2200 ms | potentiometer at 2048 |

## Observed

- 0x101 every 10 ms counting up from 0, 0x102 every 100 ms, 0x104 every 1000 ms, 0x105 every 2000 ms.
- Red changes every 500 ms, green every 250 ms, blue every 125 ms; PA0-PA2 follow them.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 23 | 125.0 ms | 125.728 on, 250.792 off, 375.73 on, 500.856 off, 625.73 on, 750.794 off … |
| `led:D7-green` | 11 | 249.9 ms | 250.781 on, 500.845 off, 750.782 on, 1000.848 off, 1250.782 on, 1500.846 off … |
| `led:D7-red` | 5 |  | 500.834 on, 1000.837 off, 1500.835 on, 2000.838 off, 2500.835 on |
| `net:PA0` | 6 | 500.0 ms | 0.538 high, 500.834 low, 1000.837 high, 1500.835 low, 2000.838 high, 2500.835 low |
| `net:PA1` | 12 | 250.0 ms | 0.538 high, 250.781 low, 500.845 high, 750.782 low, 1000.848 high, 1250.782 low … |
| `net:PA2` | 24 | 125.0 ms | 0.538 high, 125.728 low, 250.792 high, 375.73 low, 500.856 high, 625.73 low … |
| `net:PB0` | 1 |  | 0.557 high |
| `net:SBC_CAN_TXD` | 1 |  | 0.557 high |

### UART

Nothing was written on either LINFlexD.

### CAN

| ID | Direction | Frames in 3 s | Mean period | Samples |
| --- | --- | --- | --- | --- |
| 0x101 | board → vcan0 | 299 | 10 ms | 11 ms `00000000`; 21 ms `00000001`; 31 ms `00000002` |
| 0x102 | board → vcan0 | 29 | 103 ms | 101 ms `0000` |
| 0x104 | board → vcan0 | 2 |  |  |
| 0x105 | board → vcan0 | 1 |  |  |
| 0x123 | harness → board | 1 |  |  |

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 3 | 7 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde, 0x10f |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`prvTaskCheckFreeStackSpace+0x1c` (PC 0x01003b34), after 0.64 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/basics/Heartbeats-cursor/Heartbeats-cursor.elf --ms 3000 --stimulus stimulus.json --can-if vcan0 --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
