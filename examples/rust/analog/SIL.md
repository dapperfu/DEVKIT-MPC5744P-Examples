# SIL reports: Rust examples, analog

One section per flash file of [`examples/rust/analog`](.). Each image is `rust/out/<name>.elf`, built by `make rust` (release profile) from commit b7af6f6, and runs the way the [SIL reports of the C examples](../../) describe.

## SIL report: adc

**Result: PASS.** ADC_1 converts the potentiometer continuously and the LED shows bits 11, 10 and 9 of the result, low = on.

### Image

- Flash file: `rust/out/adc.elf` from [`adc.rs`](adc.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| ADC_1 | potentiometer RV1 on ADC1_AN6 (PE12) | modelled | pass |
| SIUL2 | RGB LED | modelled | pass |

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

- RV1 at 0: all three LEDs on. At 1800 ms (4095) all off. At 2200 ms (2048 = 0x800) red off, green and blue on.
- QEMU logs that auxiliary clock 0 source 2 (ADC_CLK) is not modelled; the converter still converts.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 5 |  | 0.175 on, 0.175 off, 0.177 on, 1800 off, 2200 on |
| `led:D7-green` | 5 |  | 0.175 on, 0.175 off, 0.177 on, 1800 off, 2200 on |
| `led:D7-red` | 4 |  | 0.175 on, 0.175 off, 0.177 on, 1800 off |

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 2 | 6 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x13e |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `1x mpc5744p-cgm: auxiliary clock 0 source 2 is not modelled; MOTC_CLK, SGEN_CLK and ADC_CLK stop`

#### Where the program was at the end

`main+0x1c0` (PC 0x01003300), after 74.85 s of host time.

### Blocking

None: every peripheral this image uses is modelled.

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/adc.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: sgen_flexpwm

**Result: BLOCKED.** The clock setup waits for MC_ME to report RUN0, which it never does. Past that, SGEN is not modelled and FlexPWM puts nothing on the pads.

### Image

- Flash file: `rust/out/sgen_flexpwm.elf` from [`sgen_flexpwm.rs`](sgen_flexpwm.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | clock and mode setup | MC_ME not modelled, reads 0 ([B1](../../../SIL_BLOCKING.md#b1)) | **blocked**: `MC_ME_GS[S_CURRENT_MODE] == RUN0` never becomes true, so `main` never gets past the clock setup |
| SGEN_0 | sine wave on PD7 | not modelled ([B9](../../../SIL_BLOCKING.md#b9)) | not reached |
| FlexPWM_0 | PWM pair synchronised to SGEN | registers modelled, outputs not on the pads ([B10](../../../SIL_BLOCKING.md#b10)) | not reached |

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

#### Pins and LEDs

No pin or LED driven by the firmware changed.

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 0 | 1 | 0x108 |
| `mc_me` | 46872275 | 3 | 0x0, 0x4, 0x30 |

Other model messages (`-d unimp,guest_errors`):

- `2x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0xa6` (PC 0x010031e6), after 93.08 s of host time.

### Blocking

- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)
- [B9: SGEN_0 sine wave generator](../../../SIL_BLOCKING.md#b9)
- [B10: FlexPWM outputs on the pads](../../../SIL_BLOCKING.md#b10)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/sgen_flexpwm.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: tsens

**Result: BLOCKED.** The clock setup waits for MC_ME to report RUN0, which it never does. Past that, ADC_0, the temperature sensors and the test flash calibration are not modelled.

### Image

- Flash file: `rust/out/tsens.elf` from [`tsens.rs`](tsens.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | clock and mode setup | MC_ME not modelled, reads 0 ([B1](../../../SIL_BLOCKING.md#b1)) | **blocked**: `MC_ME_GS[S_CURRENT_MODE] == RUN0` never becomes true, so `main` never gets past the clock setup |
| ADC_0 | TSENS0 and band gap | not modelled ([B11](../../../SIL_BLOCKING.md#b11)) | not reached |
| ADC_1 | TSENS1 and band gap | modelled, no TSENS input | not reached |
| TSENS, test flash | sensors and calibration constants | not modelled ([B11](../../../SIL_BLOCKING.md#b11)) | not reached |
| PIT_0 | delays | modelled | not reached |
| LINFlexD_1 | terminal output | modelled | not reached |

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

#### Pins and LEDs

No pin or LED driven by the firmware changed.

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 0 | 1 | 0x108 |
| `mc_me` | 46871810 | 3 | 0x0, 0x4, 0x30 |

Other model messages (`-d unimp,guest_errors`):

- `2x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0x152` (PC 0x01003292), after 87.44 s of host time.

### Blocking

- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)
- [B11: ADC_0, TSENS and the test flash calibration](../../../SIL_BLOCKING.md#b11)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/tsens.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
