# SIL report: Heartbeats-cursor

**Result: PASS.** The four CAN heartbeats come with their periods and counters, and the LED and PA0 to PA2 blink.

## Run

- Image: `Heartbeats-cursor.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- The acceptance test over 60 s and the faults are in [docs/verification.md](docs/verification.md).

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PA0` | 6 | 500.004 ms | 23.511 high, 524.024 low, 1024.028 high, 1524.026 low, 2024.031 high … |
| `PA1` | 12 | 250.109 ms | 23.511 high, 273.934 low, 524.044 high, 773.936 low, 1024.048 high … |
| `PA2` | 24 | 125.109 ms | 23.511 high, 148.844 low, 273.954 high, 398.846 low, 524.072 high … |
| `LED_RED` | 5 | 500.001 ms | 524.024 on, 1024.028 off, 1524.026 on, 2024.03 off, 2524.026 on |
| `LED_GREEN` | 11 | 250.001 ms | 273.934 on, 524.044 off, 773.936 on, 1024.048 off, 1273.936 on … |
| `LED_BLUE` | 23 | 125.001 ms | 148.844 on, 273.954 off, 398.846 on, 524.071 off, 648.846 on … |

| CAN frame | Count | Median period | First data |
| --- | ---: | ---: | --- |
| `0x101` | 297 | 10 ms | `00000000` |
| `0x102` | 29 | 100 ms | `0000` |
| `0x104` | 2 | 1000.004 ms | `00` |
| `0x105` | 1 | - | `ff` |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/Heartbeats-cursor/Heartbeats-cursor.elf --ms 3000 --pins PA0,PA1,PA2 --out result.json
```
