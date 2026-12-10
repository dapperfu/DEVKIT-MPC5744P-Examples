# SIL report: XBIC_DMA_MPC5744P

**Result: BLOCKED.** `Sys_Init` waits for MC_ME, which never reports the new mode. Past that, the XBIC error injection and the DMA transfer it watches are not modelled.

## Image

- Flash file: `XBIC_DMA_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | clock and mode setup | MC_ME not modelled, reads 0 ([B1](../../../SIL_BLOCKING.md#b1)) | **blocked**: `MC_ME_GS` never becomes true, so `main` never gets past the clock setup |
| XBIC_0/1 | error injection on the DMA-SRAM path | not modelled ([B8](../../../SIL_BLOCKING.md#b8)) | not reached |
| DMA_0, DMAMUX_0 | the watched transfer | not modelled ([B5](../../../SIL_BLOCKING.md#b5)) | not reached |
| LINFlexD_1 | error report | modelled | not reached |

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
| `mc_me` | 37497443 | 8 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b |

Other model messages (`-d unimp,guest_errors`):

- `5x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`Sys_Init+0xc6` (PC 0x01002db6), after 73.92 s of host time.

## Blocking

- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)
- [B8: XBIC_0/1 crossbar integrity checker](../../../SIL_BLOCKING.md#b8)
- [B5: eDMA (DMA_0) and DMAMUX_0/1](../../../SIL_BLOCKING.md#b5)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/safety/XBIC_DMA_MPC5744P/XBIC_DMA_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
