# SIL report: Turn_Signal_MPC5744P

**Result: PASS.** SW1 and SW2 work the stalk (left on red, right on blue, lane change), the potentiometer sets the flash period from 1000 to 500 ms, green is "ready", and the state goes out on CAN, UART and XCP.

## Image

- Flash file: [`Turn_Signal_MPC5744P.hex`](Turn_Signal_MPC5744P.hex) / [`Turn_Signal_MPC5744P.elf`](Turn_Signal_MPC5744P.elf), the committed image of this XCP-enabled project
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: FlexCAN_0 on `canbus0`, bridged to the host SocketCAN interface `vcan0`
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| PIT_0 | FreeRTOS tick | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| SIUL2 | SW1 (PF12), SW2 (PF13) inputs, RGB LED outputs | modelled | pass |
| ADC_1 | potentiometer RV1 on ADC1_AN6 (PE12) | modelled | pass |
| FlexCAN_0 | CAN on the board transceiver (vcan0) | modelled | pass |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| XCP on CAN | CONNECT, GET_STATUS | FlexCAN_0 modelled | pass |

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

- UART: `mode=left` after SW1, `mode=right` after SW2, `period=1000` at pot 0, `500` at 4095, `750` at 2048.
- CAN 0x140 and 0x141 every 100 ms.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 7 | 110.0 ms | 1411.563 on, 1801.579 off, 1911.562 on, 2161.561 off, 2201.579 on, 2291.561 off … |
| `led:D7-green` | 2 |  | 1.567 on, 1011.563 off |
| `led:D7-red` | 2 |  | 1011.563 on, 1411.562 off |
| `net:PB0` | 1 |  | 1.322 high |
| `net:PD9` | 1 |  | 1.262 high |
| `net:SBC_CAN_TXD` | 1 |  | 1.322 high |
| `net:SBC_LIN_TXL` | 1 |  | 1.262 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 2617 bytes:

```text
Turn_Signal_MPC5744P: CAN 0x140 and 0x141, XCP on CAN 0x7E0/0x7E1
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0    (x11)
sw1=1 sw2=0 pot=0 red=1 green=0 blue=0 mode=left lane=0 left=0 period=1000 count=0    (x2)
sw1=0 sw2=0 pot=0 red=1 green=0 blue=0 mode=left lane=1 left=3 period=1000 count=0    (x2)
sw1=0 sw2=1 pot=0 red=0 green=0 blue=1 mode=right lane=0 left=0 period=1000 count=0    (x2)
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 mode=right lane=1 left=3 period=1000 count=0
sw1=0 sw2=0 pot=4095 red=0 green=0 blue=0 mode=right lane=1 left=3 period=500 count=0
sw1=0 sw2=0 pot=4095 red=0 green=0 blue=0 mode=right lane=1 left=2 period=500 count=1
sw1=0 sw2=0 pot=4095 red=0 green=0 blue=1 mode=right lane=1 left=2 period=500 count=1    (x2)
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=1 mode=right lane=1 left=2 period=750 count=1
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=0 mode=right lane=1 left=2 period=750 count=1    (x4)
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=1 mode=right lane=1 left=1 period=750 count=2    (x3)
```

### CAN

| ID | Direction | Frames in 3 s | Mean period | Samples |
| --- | --- | --- | --- | --- |
| 0x140 | board → vcan0 | 30 | 100 ms | 2 ms `080000`; 102 ms `080000`; 202 ms `080000` |
| 0x141 | board → vcan0 | 30 | 100 ms | 2 ms `000003e800`; 102 ms `000003e800`; 202 ms `000003e800` |
| 0x123 | harness → board | 1 |  |  |

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 5 | 9 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde, 0x10f, 0x11b … |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `1x mpc5744p-cgm: auxiliary clock 0 source 2 is not modelled; MOTC_CLK, SGEN_CLK and ADC_CLK stop`

### Where the program was at the end

`prvCheckTasksWaitingTermination+0xc` (PC 0x01003fd4), after 0.93 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/applications/Turn_Signal_MPC5744P/Turn_Signal_MPC5744P.elf --ms 3000 --stimulus stimulus.json --can-if vcan0 --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
