# SIL report: FlexCAN_MPC5744P

**Result: PASS.** FlexCAN_2 in loop-back sends "Hello" to itself, the receive buffer gets it, and the UART says so.

## Image

- Flash file: `FlexCAN_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: FlexCAN_0 on `canbus0`, bridged to the host SocketCAN interface `vcan0`
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| FlexCAN_2 | loop-back transmit and receive | modelled | pass |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SIUL2 | red LED | modelled | pass |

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

- UART: "After CAN transmission, RxData reads Hello" and "MPC5744P CAN transmission test done."
- The example sends in a loop and drives the red LED on and its output buffer off on every pass, so the LED net alternates between low and floating about 470 000 times a second.
- Nothing reaches vcan0: the example uses CAN_2 in loop-back, not FlexCAN_0.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 1399122 |  | 0.244 on, 0.284 off, 0.288 on, 0.288 off, 0.292 on, 0.293 off … |
| `net:PD9` | 1 |  | 0.199 high |
| `net:PF14` | 1 |  | 0.198 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.199 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 184 bytes:

```text
Welcome to the MPC5744P FlexCAN code example!

Before CAN transmission, RxDATA is empty.

After CAN transmission, RxData reads Hello\x00\x00\x00.

MPC5744P CAN transmission test done.
```

### CAN

| ID | Direction | Frames in 3 s | Mean period | Samples |
| --- | --- | --- | --- | --- |
| 0x123 | harness → board | 1 |  | 2000 ms `0102030405060708` |

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 3 | 7 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x10d, 0x11b |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`ReceiveMsg+0x6c` (PC 0x010031e8), after 154.36 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/communication/FlexCAN_MPC5744P/FlexCAN_MPC5744P.elf --ms 3000 --stimulus stimulus.json --can-if vcan0 --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
