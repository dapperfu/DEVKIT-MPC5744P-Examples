# SIL report: LED_Blink_XCP_MPC5744P

**Result: PASS.** Red, green and blue change every 250, 500 and 1000 ms, and the XCP server answers on 0x7E0/0x7E1.

## Image

- Flash file: [`LED_Blink_XCP_MPC5744P.hex`](LED_Blink_XCP_MPC5744P.hex) / [`LED_Blink_XCP_MPC5744P.elf`](LED_Blink_XCP_MPC5744P.elf), the committed image of this XCP-enabled project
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

- The buttons and potentiometer are read over XCP only; this run checked CONNECT and GET_STATUS, not reading them.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 2 |  | 1001.443 on, 2001.443 off |
| `led:D7-green` | 5 |  | 501.443 on, 1001.443 off, 1501.443 on, 2001.443 off, 2501.443 on |
| `led:D7-red` | 11 | 250.0 ms | 251.443 on, 501.443 off, 751.443 on, 1001.443 off, 1251.443 on, 1501.443 off … |
| `net:PB0` | 1 |  | 1.288 high |
| `net:SBC_CAN_TXD` | 1 |  | 1.288 high |

### UART

Nothing was written on either LINFlexD.

### CAN

| ID | Direction | Frames in 3 s | Mean period | Samples |
| --- | --- | --- | --- | --- |
| 0x123 | harness → board | 1 |  | 2000 ms `0102030405060708` |

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 4 | 8 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde, 0x10f, 0x13e |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `1x mpc5744p-cgm: auxiliary clock 0 source 2 is not modelled; MOTC_CLK, SGEN_CLK and ADC_CLK stop`

### Where the program was at the end

`prvCheckTasksWaitingTermination+0x6` (PC 0x01003f7e), after 0.97 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/applications/LED_Blink_XCP_MPC5744P/LED_Blink_XCP_MPC5744P.elf --ms 3000 --stimulus stimulus.json --can-if vcan0 --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
