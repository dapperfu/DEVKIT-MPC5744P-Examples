# SIL report: Hello_World_FreeRTOS

**Result: PASS.** The three FreeRTOS tasks blink red, green and blue at 0.25, 0.5 and 0.125 Hz (changes every 2000, 1000 and 4000 ms), and PA0-PA2 follow them.

## Image

- Flash file: `Hello_World_FreeRTOS.elf`, built by `make` in this directory (default LLVM toolchain) from commit c11f8e9
- Simulator: `qemu-system-e200` of the e200 fork, QEMU 11.2.50 (branch e200-vle-v3, git c41b79512e), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4,sleep=off` (16 ns per instruction), strict lockstep through the harness interface (`sil=`, `sil-strict=on`), 1 ms quantum, 9 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-23, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | modelled | pass: start-up completes; no unimplemented-device access logged |
| PIT_0 | FreeRTOS tick | modelled | pass |
| INTC_0 | software vector mode interrupts | modelled | pass |
| SIUL2 | RGB LED, PA0-PA2 mirrors | modelled | pass |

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

The example reads none of these inputs; the LEDs do not react to them.

## Observed

- Red changes every 2000 ms, green every 1000 ms, blue every 4000 ms, from 2.0 ms on.

### Pins and LEDs

| Signal | Changes in 9 s | Time between changes | Changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 3 | 4000.0 ms | 1.964 on, 4001.973 off, 8001.973 on |
| `led:D7-green` | 9 | 1000.0 ms | 1.978 on, 1001.970 off, 2001.978 on, 3001.970 off, 4001.987 on, 5001.970 off … 8001.987 on |
| `led:D7-red` | 5 | 2000.0 ms | 1.971 on, 2001.971 off, 4001.980 on, 6001.971 off, 8001.980 on |
| `net:PA0` | 6 | 2000.0 ms | 1.849 high, 1.971 low, 2001.971 high, 4001.980 low, 6001.971 high, 8001.980 low |
| `net:PA1` | 10 | 1000.0 ms | 1.850 high, 1.978 low, 1001.970 high, 2001.978 low … 8001.987 low |
| `net:PA2` | 4 | 4000.0 ms | 1.850 high, 1.965 low, 4001.973 high, 8001.973 low |

### UART

Nothing was written on either LINFlexD.

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

None. No other model messages (`-d unimp,guest_errors`).

### Where the program was at the end

`prvCheckTasksWaitingTermination+0xa` (PC 0x01003816), after 4.32 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC`, its `qemu-system-e200` in `$QEMU` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu "$QEMU" --qemu-src "$QEMU_SRC" --elf examples/basics/Hello_World_FreeRTOS/Hello_World_FreeRTOS.elf --ms 9000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
