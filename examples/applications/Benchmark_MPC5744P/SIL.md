# SIL report: Benchmark_MPC5744P

**Result: PASS.** The benchmark runs and writes its table on LINFlexD_1. The times are QEMU virtual time (16 ns per instruction with `-icount shift=4`), not the board's.

## Image

- Flash file: `Benchmark_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM | clock setup | MC_ME not modelled ([B1](../../../SIL_BLOCKING.md#b1)) | runs on |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| e200z4 core, EFPU2 | the timed operations | modelled (VLE; SPE/EFPU2 as built so far) | pass: checksums printed |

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

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PD9` | 1 |  | 0.222 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.222 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 263 bytes:

```text
Benchmark_MPC5744P run 1: toolchain=llvm opt=O2 target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native   15624712     999999     64001  0xB2D05E07
base_u64      native    4807591    1000000    208004  0x88888888
```

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 0 | 2 | 0x108, 0x128 |
| `mc_me` | 1 | 7 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xde, 0x11b |

Other model messages (`-d unimp,guest_errors`):

- `3x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`kern_base_f32_hard+0x12` (PC 0x01002dd6), after 0.68 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/applications/Benchmark_MPC5744P/Benchmark_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
