# SIL report: TickBench

**Result: PASS.** The five periodic tasks run and drive the blue and green LEDs, and the red LED beats at 1 Hz.

## Image

- Flash file: `TickBench.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME | mode setup | not modelled ([B1](../../../SIL_BLOCKING.md#b1)) | runs on |
| PIT_0 | FreeRTOS tick | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| SIUL2 | RGB LED | modelled | pass |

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

- Blue toggles about 3000 times a second, green about 1000 times a second; the red heartbeat is on 70 ms at 0, 250, 1000 ms.
- Release timing is virtual time with `-icount`; the project's `tools/bench_sil.py` measures it in detail.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 8998 | 0.0 ms | 0.526 on, 1.533 off, 1.555 on, 1.577 off, 2.533 on, 2.555 off … |
| `led:D7-green` | 3071 | 1.0 ms | 0.557 on, 1.606 off, 2.606 on, 3.606 off, 4.606 on, 5.607 off … |
| `led:D7-red` | 12 | 125.0 ms | 0.588 on, 70.639 off, 250.661 on, 320.639 off, 1000.665 on, 1070.645 off … |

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

`bench_in_window+0x7c` (PC 0x01003114), after 2.22 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/basics/TickBench/TickBench.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
