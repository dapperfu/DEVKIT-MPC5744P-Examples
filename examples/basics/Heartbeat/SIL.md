# SIL report: Heartbeat

**Result: PASS.** All four CAN heartbeats arrive on vcan0 with their periods and counters, and the RGB LED blinks at 1, 2 and 4 Hz.

## Image

- Flash file: `Heartbeat.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: FlexCAN_0 on `canbus0`, bridged to the host SocketCAN interface `vcan0`
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME | mode setup | not modelled ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops wait for 0 |
| PIT_0 | FreeRTOS tick | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| FlexCAN_0 | CAN on the board transceiver (vcan0) | modelled | pass |
| SIUL2 | RGB LED | modelled | pass |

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

- 0x101 (U32, +1) every 10 ms, 0x102 (U16) every 100 ms, 0x104 (U8 inc) every 1000 ms, 0x105 (U8 dec, starts at 0xFF) every 2000 ms: 300, 30, 3 and 2 frames in 3 s.
- Red changes every 500 ms, green every 250 ms, blue every 125 ms.
- The project's own SIL tests (`make sil-test`) check this image in more depth.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 24 | 125.0 ms | 0.754 on, 125.652 off, 250.715 on, 375.652 off, 500.778 on, 625.652 off … |
| `led:D7-green` | 12 | 250.0 ms | 0.764 on, 250.705 off, 500.767 on, 750.704 off, 1000.769 on, 1250.704 off … |
| `led:D7-red` | 6 | 500.0 ms | 0.773 on, 500.757 off, 1000.758 on, 1500.757 off, 2000.76 on, 2500.756 off |
| `net:PB0` | 1 |  | 0.485 high |
| `net:SBC_CAN_TXD` | 1 |  | 0.485 high |

### UART

Nothing was written on either LINFlexD.

### CAN

| ID | Direction | Frames in 3 s | Mean period | Samples |
| --- | --- | --- | --- | --- |
| 0x101 | board → vcan0 | 300 | 10 ms | 1 ms `00000000`; 11 ms `00000001`; 21 ms `00000002` |
| 0x102 | board → vcan0 | 30 | 100 ms | 1 ms `0000`; 101 ms `0001` |
| 0x104 | board → vcan0 | 3 | 1000 ms | 1 ms `00` |
| 0x105 | board → vcan0 | 2 |  | 1 ms `ff` |
| 0x123 | harness → board | 1 |  |  |

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 3 | 7 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde, 0x10f |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`prvTaskCheckFreeStackSpace+0x18` (PC 0x01004c54), after 0.64 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/basics/Heartbeat/Heartbeat.elf --ms 3000 --stimulus stimulus.json --can-if vcan0 --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
