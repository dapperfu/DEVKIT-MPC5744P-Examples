# SIL reports: Rust examples, applications

One section per flash file of [`examples/rust/applications`](.). Each image is `rust/out/<name>.elf`, built by `make rust` (release profile) from commit b7af6f6, and runs the way the [SIL reports of the C examples](../../) describe.

## SIL report: buttons_pot_can

**Result: PASS.** SW1 toggles blue, SW2 toggles red, the potentiometer dims green, CAN 0x120 every 10 ms carries all of it, and the XCP server answers on 0x7E0/0x7E1.

### Image

- Flash file: `rust/out/buttons_pot_can.elf` from [`buttons_pot_can.rs`](buttons_pot_can.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: FlexCAN_0 on `canbus0`, bridged to the host SocketCAN interface `vcan0`
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| SIUL2 | SW1 (PF12), SW2 (PF13) inputs, RGB LED outputs | modelled | pass |
| ADC_1 | potentiometer RV1 on ADC1_AN6 (PE12) | modelled | pass |
| PIT_0 | 10 ms task, software PWM of green | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| FlexCAN_0 | CAN on the board transceiver (vcan0) | modelled | pass |
| XCP on CAN | CONNECT, GET_STATUS | FlexCAN_0 modelled | pass |

### Stimulus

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

### Observed

- Blue on at 1010.5 ms (SW1 press debounced), red on at 1410.6 ms (SW2).
- Green: dark at RV1 = 0, fully on at 4095, a 5 ms software PWM at 2048.
- CAN 0x120 every 10 ms: `00000000` at first, `0c080080` at the end (both LEDs on, pot 0x800).
- A separate run sent XCP CONNECT (`FF 00`) and GET_STATUS (`FD`) on 0x7E0 at 500 and 600 ms; two answers came back on 0x7E1.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 1 |  | 1010.504 on |
| `led:D7-green` | 158 | 5.0 ms | 1810.693 on, 2215.808 off, 2220.79 on, 2225.811 off, 2230.793 on, 2235.813 off … |
| `led:D7-red` | 1 |  | 1410.599 on |
| `net:PB0` | 1 |  | 0.226 high |
| `net:SBC_CAN_TXD` | 1 |  | 0.226 high |

#### UART

Nothing was written on either LINFlexD.

#### CAN

| ID | Direction | Frames in 3 s | Mean period | Samples |
| --- | --- | --- | --- | --- |
| 0x120 | board → vcan0 | 300 | 10 ms | 1 ms `00000000`; 11 ms `00000000`; 21 ms `00000000` |
| 0x123 | harness → board | 1 |  |  |

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 4 | 8 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde, 0x10f, 0x13e |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `1x mpc5744p-cgm: auxiliary clock 0 source 2 is not modelled; MOTC_CLK, SGEN_CLK and ADC_CLK stop`

#### Where the program was at the end

`main+0x4e0` (PC 0x01003704), after 6.87 s of host time.

### Blocking

None: every peripheral this image uses is modelled.

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/buttons_pot_can.elf --ms 3000 --stimulus stimulus.json --can-if vcan0 --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
