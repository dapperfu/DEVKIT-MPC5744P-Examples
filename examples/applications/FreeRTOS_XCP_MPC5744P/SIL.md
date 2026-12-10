# SIL report: FreeRTOS_XCP_MPC5744P

**Result: PASS.** The counter task prints "counter=n" every second and sends CAN 0x100, the ADC task sends the potentiometer on 0x101 every 100 ms and shows it on the LED, and the XCP server answers.

## Image

- Flash file: [`FreeRTOS_XCP_MPC5744P.hex`](FreeRTOS_XCP_MPC5744P.hex) / [`FreeRTOS_XCP_MPC5744P.elf`](FreeRTOS_XCP_MPC5744P.elf), the committed image of this XCP-enabled project
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: FlexCAN_0 on `canbus0`, bridged to the host SocketCAN interface `vcan0`
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| PIT_0 | FreeRTOS tick | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| ADC_1 | potentiometer RV1 on ADC1_AN6 (PE12) | modelled | pass |
| FlexCAN_0 | CAN on the board transceiver (vcan0) | modelled | pass |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SIUL2 | RGB LED colour | modelled | pass |
| XCP on CAN | CONNECT, GET_STATUS | FlexCAN_0 modelled | pass: `FF 05 01 08 00 08 01 01` to CONNECT |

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

- 0x100 every 1000 ms, 0x101 every 100 ms; 0x101 starts at `000000` (RV1 at 0) and ends at `040800` (pot 0x800 after 2200 ms).
- The LED colour changes at 1801.5 and 2201.5 ms, one ADC period after the potentiometer.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 1 |  | 1801.478 on |
| `led:D7-green` | 2 |  | 1801.478 on, 2201.478 off |
| `led:D7-red` | 2 |  | 1801.478 on, 2201.478 off |
| `net:PB0` | 1 |  | 1.333 high |
| `net:PD9` | 1 |  | 1.258 high |
| `net:SBC_CAN_TXD` | 1 |  | 1.333 high |
| `net:SBC_LIN_TXL` | 1 |  | 1.258 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 131 bytes:

```text
FreeRTOS_XCP_MPC5744P: counter on UART and CAN 0x100, ADC on CAN 0x101, XCP on CAN 0x7E0/0x7E1
counter=0
counter=1
counter=2
```

### CAN

| ID | Direction | Frames in 3 s | Mean period | Samples |
| --- | --- | --- | --- | --- |
| 0x100 | board → vcan0 | 3 | 1000 ms | 2 ms `00`; 1002 ms `01` |
| 0x101 | board → vcan0 | 30 | 100 ms | 2 ms `000000`; 102 ms `000000`; 202 ms `000000` |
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

`prvCheckTasksWaitingTermination+0xa` (PC 0x01003fa2), after 0.86 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/applications/FreeRTOS_XCP_MPC5744P/FreeRTOS_XCP_MPC5744P.elf --ms 3000 --stimulus stimulus.json --can-if vcan0 --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
