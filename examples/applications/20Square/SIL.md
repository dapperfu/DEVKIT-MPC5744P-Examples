# SIL report: 20Square

**Result: PARTIAL.** The heartbeat (red 1 Hz, blue 2 Hz) runs, but the ten GPIO square waves do not: they are timed by STM_0, which is not modelled, and the ten FlexPWM square waves are not put on the pads by the model.

## Image

- Flash file: `20Square.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| PIT_0 | heartbeat tick | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| SIUL2 | heartbeat LEDs, ten GPIO outputs | modelled | pass for the LEDs |
| STM_0 | timing of the GPIO square waves | not modelled ([B3](../../../SIL_BLOCKING.md#b3)) | **blocked**: each GPIO output changes once |
| FlexPWM_0/1 | ten square waves, 125 kHz to 4 MHz | registers modelled, outputs not on the pads ([B10](../../../SIL_BLOCKING.md#b10)) | **not testable** |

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

- Red: 70 ms pulses at 0, 250, 1000, 1250 ms …; blue at twice the rate.
- About 6 million reads of the STM_0 slot in 3 s; the GPIO outputs (PA9, PC14, PD10 …) change once at start-up.
- The project's `make sil-test` skips until the QEMU tree has its pin capture.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 24 | 70.0 ms | 0.623 on, 70.624 off, 125.624 on, 195.624 off, 500.624 on, 570.624 off … |
| `led:D7-red` | 12 | 125.0 ms | 0.622 on, 70.623 off, 250.623 on, 320.623 off, 1000.623 on, 1070.623 off … |
| `net:LT_PD10` | 2 |  | 0.616 low, 0.621 high |
| `net:LT_PD11` | 2 |  | 0.616 low, 0.621 high |
| `net:LT_PD14` | 2 |  | 0.616 low, 0.621 high |
| `net:LT_PF0` | 2 |  | 0.616 low, 0.621 high |
| `net:LT_PG3` | 2 |  | 0.616 low, 0.621 high |
| `net:LT_PG4` | 2 |  | 0.616 low, 0.621 high |
| `net:PA0` | 1 |  | 0.602 low |
| `net:PA1` | 1 |  | 0.602 low |
| `net:PA8` | 1 |  | 0.6 low |
| `net:PA9` | 2 |  | 0.616 low, 0.621 high |
| `net:PB6` | 1 |  | 0.601 low |
| `net:PC14` | 2 |  | 0.621 low, 0.621 high |
| `net:PD10` | 2 |  | 0.616 low, 0.621 high |
| `net:PD11` | 2 |  | 0.616 low, 0.621 high |
| `net:PD14` | 2 |  | 0.616 low, 0.621 high |
| `net:PE13` | 1 |  | 0.6 low |
| `net:PE14` | 2 |  | 0.621 low, 0.621 high |
| `net:PF0` | 2 |  | 0.616 low, 0.621 high |
| `net:PF3` | 1 |  | 0.601 low |
| `net:PF4` | 1 |  | 0.604 low |
| `net:PF5` | 1 |  | 0.604 low |
| `net:PF6` | 1 |  | 0.603 low |
| `net:PF7` | 1 |  | 0.603 low |
| `net:PF8` | 1 |  | 0.605 low |
| `net:PG3` | 2 |  | 0.616 low, 0.621 high |
| `net:PG4` | 2 |  | 0.616 low, 0.621 high |
| `net:PG6` | 2 |  | 0.616 low, 0.621 high |

### UART

Nothing was written on either LINFlexD.

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 7 | 6 | 0x108, 0x128 |
| `mc_me` | 4 | 8 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde, 0x150, 0x1bf |
| `stm_0` | 6037252 | 3 | 0x0, 0x4 |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `1x mpc5744p-cgm: auxiliary clock 0 source 2 is not modelled; MOTC_CLK, SGEN_CLK and ADC_CLK stop`

### Where the program was at the end

`sq_heart_poll+0x6` (PC 0x0100355e), after 15.07 s of host time.

## Blocking

- [B3: STM_0 system timer](../../../SIL_BLOCKING.md#b3)
- [B10: FlexPWM outputs on the pads](../../../SIL_BLOCKING.md#b10)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/applications/20Square/20Square.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
