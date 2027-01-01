# SIL report: HeartBeatCAN

**Result: PASS.** The four counters come on CAN with their periods, and the LED breathes with a carrier of 20 kHz.

## Run

- Image: `HeartBeatCAN.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- `make sil-test` checks it over 5 s.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 2 | 0.0000625 ms | 23.896 on, 23.896 off |
| `LED_GREEN` | 116374 | 0.0247 ms | 58.697 on, 58.697 off, 58.747 on, 58.747 off, 58.797 on … |
| `LED_BLUE` | 2 | 0.0000125 ms | 23.896 on, 23.896 off |

| CAN frame | Count | Median period | First data |
| --- | ---: | ---: | --- |
| `0x100` | 3 | 1000.044 ms | `00` |
| `0x101` | 6 | 499.962 ms | `ff` |
| `0x102` | 30 | 100 ms | `0000` |
| `0x103` | 59 | 50.001 ms | `ffff` |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/HeartBeatCAN/HeartBeatCAN.elf --ms 3000 --out result.json
```
