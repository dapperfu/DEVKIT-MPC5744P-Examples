# SIL reports: Rust examples, basics

One section per flash file of [`examples/rust/basics`](.). Each image is `rust/out/<name>.elf`, built by `make rust` (release profile) from commit b7af6f6, and runs the way the [SIL reports of the C examples](../../) describe.

## SIL report: hello_world

**Result: PARTIAL.** The red LED comes on and stays on, as on the board. CLKOUT0 (IRCOSC / 10 = 1.6 MHz on PB6) cannot be seen: the pad is switched to the clock output, but the model puts no clock on it.

### Image

- Flash file: `rust/out/hello_world.elf` from [`hello_world.rs`](hello_world.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| SIUL2 | red LED PC11, PB6 as CLKOUT0 | modelled | pass: LED on at 0.2 ms; PB6 switched to its peripheral function |
| MC_CGM | CLKOUT0 = IRCOSC / 10 | registers stored, output clock not modelled ([B2](../../../SIL_BLOCKING.md#b2)) | **not testable**: no edges on PB6 |
| PFLASH, PRAMC | flash and RAM wait states | unimplemented slots, writes ignored | harmless |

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

- `net:PB6` goes to `periph` at 0.2 ms and never changes: no 1.6 MHz clock.
- The LED stays on for the whole run; the program idles in `main`.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 1 |  | 0.176 on |
| `net:PB6` | 1 |  | 0.176 periph |

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `pflash` | 0 | 3 | 0x0, 0x8, 0xc |
| `pram` | 0 | 1 | 0x0 |

Other model messages (`-d unimp,guest_errors`):

- `3x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0xd2` (PC 0x01003212), after 12.53 s of host time.

### Blocking

- [B2: CLKOUT0 on a pad (MC_CGM output clock)](../../../SIL_BLOCKING.md#b2)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/hello_world.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: hello_world_pll

**Result: PARTIAL.** The red LED comes on, as on the board. CLKOUT0 (PLL0 / 10 = 16 MHz on PB6) cannot be seen, and the PLL is not modelled: the mode change ends only because MC_ME reads 0.

### Image

- Flash file: `rust/out/hello_world_pll.elf` from [`hello_world_pll.rs`](hello_world_pll.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| SIUL2 | red LED PC11, PB6 as CLKOUT0 | modelled | pass: LED on, PB6 switched to CLKOUT0 |
| MC_CGM | CLKOUT0 = PLL0 / 10 | output clock not modelled ([B2](../../../SIL_BLOCKING.md#b2)) | **not testable**: no edges on PB6 |
| PFLASH, PRAMC | flash and RAM wait states | unimplemented slots, writes ignored | harmless |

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

- `net:PB6` goes to `periph` at 0.2 ms and never changes.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 1 |  | 0.176 on |
| `net:PB6` | 1 |  | 0.177 periph |

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 1 | 3 | 0x0, 0x4, 0x2c |
| `pflash` | 0 | 3 | 0x0, 0x8, 0xc |
| `pram` | 0 | 1 | 0x0 |

Other model messages (`-d unimp,guest_errors`):

- `7x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0x160` (PC 0x010032a0), after 11.88 s of host time.

### Blocking

- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)
- [B2: CLKOUT0 on a pad (MC_CGM output clock)](../../../SIL_BLOCKING.md#b2)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/hello_world_pll.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: hello_world_pll_interrupt

**Result: PASS.** Three PIT channels toggle the red, green and blue LED every 1000, 500 and 250 ms, and the software interrupt toggles PA0 every fourth PIT0 interrupt, as on the board.

### Image

- Flash file: `rust/out/hello_world_pll_interrupt.elf` from [`hello_world_pll_interrupt.rs`](hello_world_pll_interrupt.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| PIT_0 | periodic interrupts | modelled | pass |
| INTC_0 | PIT vectors and software interrupt 1 (SSCIR1) | modelled | pass |
| SIUL2 | LEDs PC11-PC13, external LED PA0 | modelled | pass |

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

- Red changes every 1000 ms, green every 500 ms, blue every 250 ms (PIT0, PIT1, PIT2).
- A second run of 9 s shows PA0 (software interrupt 1) going low at 4000 ms and high at 8000 ms: every fourth PIT0 interrupt, as `PIT0_isr` asks.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 13 | 250.0 ms | 0.176 on, 0.176 off, 250.178 on, 500.178 off, 750.178 on, 1000.178 off … |
| `led:D7-green` | 7 | 500.0 ms | 0.176 on, 0.176 off, 500.179 on, 1000.18 off, 1500.179 on, 2000.18 off … |
| `led:D7-red` | 4 |  | 0.175 on, 0.176 off, 1000.178 on, 2000.178 off |
| `net:PA0` | 2 |  | 0.176 low, 0.176 high |
| `net:PC10` | 1 |  | 0.176 low |
| `net:PC14` | 1 |  | 0.177 low |

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 2 | 6 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0x272` (PC 0x010035f6), after 0.58 s of host time.

### Blocking

None: every peripheral this image uses is modelled.

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/hello_world_pll_interrupt.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: rgb_led_blink

**Result: PASS.** Red, green and blue change every 1000, 500 and 250 ms, from three polled PIT channels.

### Image

- Flash file: `rust/out/rgb_led_blink.elf` from [`rgb_led_blink.rs`](rgb_led_blink.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| PIT_0 | polled delays | modelled | pass |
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

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 12 | 250.0 ms | 0.175 on, 250.176 off, 500.176 on, 750.176 off, 1000.176 on, 1250.176 off … |
| `led:D7-green` | 6 | 500.0 ms | 0.175 on, 500.176 off, 1000.176 on, 1500.176 off, 2000.176 on, 2500.176 off |
| `led:D7-red` | 3 |  | 0.175 on, 1000.176 off, 2000.176 on |

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 2 | 6 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0x186` (PC 0x010032c6), after 12.35 s of host time.

### Blocking

None: every peripheral this image uses is modelled.

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/rgb_led_blink.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
