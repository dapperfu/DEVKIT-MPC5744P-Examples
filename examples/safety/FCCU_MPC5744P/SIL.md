# SIL report: FCCU_MPC5744P

**Result: BLOCKED.** `FCCU_Init` waits for `FCCU_CTRL[OPS]` to say the operation finished; FCCU is not modelled and the bit never sets.

## Image

- Flash file: `FCCU_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM | clock setup | MC_ME not modelled ([B1](../../../SIL_BLOCKING.md#b1)) | runs on |
| FCCU | fake fault, SAFE mode, clear | not modelled ([B6](../../../SIL_BLOCKING.md#b6)) | **blocked** |
| SIUL2 | SW1, SW2, red LED | modelled | not reached |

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

- About 27 million reads of the FCCU slot in 3 s; the button presses have no effect.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 2 |  | 0.176 on, 0.176 off |

### UART

Nothing was written on either LINFlexD.

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `fccu` | 26784142 | 2 | 0x0, 0x80, 0x90 |
| `mc_cgm` | 0 | 1 | 0x108 |
| `mc_me` | 2 | 7 | 0x0, 0x4, 0x28, 0x2c, 0x30 |

Other model messages (`-d unimp,guest_errors`):

- `2x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`FCCU_Init+0x1e` (PC 0x01002d66), after 53.17 s of host time.

## Blocking

- [B6: FCCU](../../../SIL_BLOCKING.md#b6)
- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/safety/FCCU_MPC5744P/FCCU_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
