# SIL report: Heartbeat

**Result: PASS.** The four CAN heartbeats come with their periods and counters, and the LED blinks at 1, 2 and 4 Hz.

## Run

- Image: `Heartbeat.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- The acceptance test over 60 s and the faults are in [docs/verification.md](docs/verification.md).

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 6 | 499.997 ms | 21.03 on, 520.999 off, 1021.001 on, 1520.998 off, 2021.003 on … |
| `LED_GREEN` | 12 | 249.897 ms | 21.013 on, 270.91 off, 521.018 on, 770.91 off, 1021.02 on … |
| `LED_BLUE` | 24 | 124.891 ms | 20.997 on, 145.821 off, 270.93 on, 395.821 off, 521.047 on … |

| CAN frame | Count | Median period | First data |
| --- | ---: | ---: | --- |
| `0x101` | 298 | 10 ms | `00000000` |
| `0x102` | 30 | 100 ms | `0000` |
| `0x104` | 3 | 1000.06 ms | `00` |
| `0x105` | 2 | 1999.882 ms | `ff` |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/Heartbeat/Heartbeat.elf --ms 3000 --out result.json
```
