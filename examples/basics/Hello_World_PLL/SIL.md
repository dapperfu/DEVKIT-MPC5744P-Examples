# SIL report: Hello_World_PLL

**Result: PARTIAL.** The red LED comes on, as on the board. CLKOUT0 (PLL0 / 10 = 16 MHz on PB6) cannot be seen, and the PLL is not modelled: the mode change ends only because MC_ME reads 0.

## Image

- Flash file: `Hello_World_PLL.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| SIUL2 | red LED PC11, PB6 as CLKOUT0 | modelled | pass: LED on, PB6 switched to CLKOUT0 |
| MC_CGM | CLKOUT0 = PLL0 / 10 | output clock not modelled ([B2](../../../SIL_BLOCKING.md#b2)) | **not testable**: no edges on PB6 |
| PFLASH, PRAMC | flash and RAM wait states | unimplemented slots, writes ignored | harmless |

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

- `net:PB6` goes to `periph` at 0.2 ms and never changes.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 1 |  | 0.177 on |
| `net:PB6` | 1 |  | 0.177 periph |

### UART

Nothing was written on either LINFlexD.

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 1 | 3 | 0x0, 0x4, 0x2c |
| `pflash` | 0 | 3 | 0x0, 0x8, 0xc |
| `pram` | 0 | 1 | 0x0 |

Other model messages (`-d unimp,guest_errors`):

- `7x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`main+0x3a` (PC 0x01002bba), after 11.99 s of host time.

## Blocking

- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)
- [B2: CLKOUT0 on a pad (MC_CGM output clock)](../../../SIL_BLOCKING.md#b2)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/basics/Hello_World_PLL/Hello_World_PLL.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
