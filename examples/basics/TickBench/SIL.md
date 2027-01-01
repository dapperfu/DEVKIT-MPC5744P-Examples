# SIL report: TickBench

**Result: PASS.** The tasks run and drive the green LED, red beats at 1 Hz and blue follows the potentiometer.

## Run

- Image: `TickBench.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- The comparison of all five variants is in [RESULTS.md](RESULTS.md).

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 12 | 70.032 ms | 49.145 on, 119.176 off, 299.265 on, 369.177 off, 1049.275 on … |
| `LED_GREEN` | 3021 | 1 ms | 48.989 on, 50.071 off, 51.071 on, 52.071 off, 53.071 on … |
| `LED_BLUE` | 159 | 5 ms | 1809.188 on, 2214.187 off, 2219.188 on, 2224.132 off, 2229.242 on … |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/TickBench/TickBench.elf --ms 3000 --out result.json
```
