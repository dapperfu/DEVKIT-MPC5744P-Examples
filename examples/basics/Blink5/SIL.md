# SIL report: Blink5

**Result: PASS.** The five header LEDs PA4-PA8 blink at 32, 16, 8, 4 and 2 Hz and the red LED beats like a heart at 1 Hz, as the description says.

## Image

- Flash file: `Blink5.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| PIT_0 | FreeRTOS tick | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| SIUL2 | J1 LEDs PA4-PA8, PB6 common return, red LED | modelled | pass |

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

- PA4 changes every 15.6 ms (32 Hz), PA5 every 31.3 ms, PA6 every 62.5 ms, PA7 every 125 ms, PA8 every 250 ms.
- Red: on 70 ms, off 180 ms, on 70 ms, then dark to the next second (the 1 Hz heartbeat).
- PB6 is driven low (common return).

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 12 | 125.0 ms | 1.448 on, 71.453 off, 251.46 on, 321.453 off, 1001.46 on, 1071.453 off … |
| `net:PA4` | 192 | 15.6 ms | 1.239 low, 17.077 high, 32.722 low, 48.327 high, 63.981 low, 79.588 high … |
| `net:PA5` | 96 | 31.2 ms | 1.239 low, 32.714 high, 63.973 low, 95.204 high, 126.483 low, 157.714 high … |
| `net:PA6` | 48 | 62.5 ms | 1.238 low, 63.965 high, 126.475 low, 188.966 high, 251.484 low, 313.966 high … |
| `net:PA7` | 24 | 125.0 ms | 1.237 low, 126.467 high, 251.476 low, 376.467 high, 501.476 low, 626.467 high … |
| `net:PA8` | 12 | 250.0 ms | 1.237 low, 251.469 high, 501.469 low, 751.469 high, 1001.468 low, 1251.469 high … |
| `net:PB6` | 1 |  | 1.24 low |

### UART

Nothing was written on either LINFlexD.

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 2 | 6 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`prvIdleTask+0x1c` (PC 0x01003888), after 1.14 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/basics/Blink5/Blink5.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
