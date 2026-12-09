# SIL report: Hello_World_PLL_Interrupt

**Result: PASS.** Three PIT channels toggle the red, green and blue LED every 1000, 500 and 250 ms, and the software interrupt toggles PA0 every fourth PIT0 interrupt, as on the board.

## Image

- Flash file: `Hello_World_PLL_Interrupt.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| PIT_0 | periodic interrupts | modelled | pass |
| INTC_0 | PIT vectors and software interrupt 1 (SSCIR1) | modelled | pass |
| SIUL2 | LEDs PC11-PC13, external LED PA0 | modelled | pass |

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

- Red changes every 1000 ms, green every 500 ms, blue every 250 ms (PIT0, PIT1, PIT2).
- A second run of 9 s shows PA0 (software interrupt 1) going low at 4000 ms and high at 8000 ms: every fourth PIT0 interrupt, as `PIT0_isr` asks.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 13 | 250.0 ms | 0.177 on, 0.177 off, 250.179 on, 500.179 off, 750.179 on, 1000.179 off … |
| `led:D7-green` | 7 | 500.0 ms | 0.176 on, 0.176 off, 500.179 on, 1000.18 off, 1500.179 on, 2000.18 off … |
| `led:D7-red` | 4 |  | 0.176 on, 0.176 off, 1000.178 on, 2000.178 off |
| `net:PA0` | 2 |  | 0.177 low, 0.177 high |
| `net:PC10` | 1 |  | 0.177 low |
| `net:PC14` | 1 |  | 0.177 low |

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

`main+0x72` (PC 0x01002bf2), after 0.66 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/basics/Hello_World_PLL_Interrupt/Hello_World_PLL_Interrupt.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
