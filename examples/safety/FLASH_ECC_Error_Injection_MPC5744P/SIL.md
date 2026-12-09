# SIL report: FLASH_ECC_Error_Injection_MPC5744P

**Result: BLOCKED.** `Sys_Init` waits for `MC_ME_GS[S_PLL0]`, which never sets. Past that, flash over-programming, ECC errors, MEMU and FCCU are not modelled.

## Image

- Flash file: `FLASH_ECC_Error_Injection_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | clock and mode setup | MC_ME not modelled, reads 0 ([B1](../../../SIL_BLOCKING.md#b1)) | **blocked**: `MC_ME_GS[S_PLL0]` never becomes true, so `main` never gets past the clock setup |
| C55FMC | over-program a flash word | not modelled ([B7](../../../SIL_BLOCKING.md#b7)) | not reached |
| MEMU | error report | not modelled ([B7](../../../SIL_BLOCKING.md#b7)) | not reached |
| FCCU | alarm interrupt | not modelled ([B6](../../../SIL_BLOCKING.md#b6)) | not reached |
| LINFlexD_1 | terminal output | modelled | not reached |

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

### Pins and LEDs

No pin or LED driven by the firmware changed.

### UART

Nothing was written on either LINFlexD.

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 1 | 2 | 0x100, 0x108 |
| `mc_me` | 37497772 | 6 | 0x0, 0x4, 0x2c, 0x80 |

Other model messages (`-d unimp,guest_errors`):

- `5x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`Sys_Init+0xb4` (PC 0x01002d5c), after 74.7 s of host time.

## Blocking

- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)
- [B7: MEMU, C55FMC flash over-programming and flash ECC](../../../SIL_BLOCKING.md#b7)
- [B6: FCCU](../../../SIL_BLOCKING.md#b6)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/safety/FLASH_ECC_Error_Injection_MPC5744P/FLASH_ECC_Error_Injection_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
