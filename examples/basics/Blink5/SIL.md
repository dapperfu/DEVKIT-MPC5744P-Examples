# SIL report: Blink5

**Result: PASS.** PA4 to PA8 blink at 32, 16, 8, 4 and 2 Hz, red beats at 1 Hz and blue follows the potentiometer.

## Run

- Image: `Blink5.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- `make sil-test` checks all of it: 22 checks pass.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PA4` | 186 | 15.625 ms | 96.453 high, 112.096 low, 127.703 high, 143.346 low, 158.971 high … |
| `PA5` | 94 | 31.25 ms | 50.499 low, 112.1 high, 143.351 low, 174.582 high, 205.851 low … |
| `PA6` | 47 | 62.5 ms | 50.5 low, 143.355 high, 205.855 low, 268.355 high, 330.873 low … |
| `PA7` | 24 | 125.017 ms | 50.501 low, 205.859 high, 330.877 low, 455.859 high, 580.877 low … |
| `PA8` | 12 | 250 ms | 50.502 low, 330.881 high, 580.881 low, 830.881 high, 1080.881 low … |
| `PB6` | 1 | - | 50.503 low |
| `LED_RED` | 12 | 70 ms | 80.84 on, 150.829 off, 330.829 on, 400.829 off, 1080.829 on … |
| `LED_BLUE` | 160 | 5.003 ms | 1800.831 on, 2205.828 off, 2210.831 on, 2215.828 off, 2220.831 on … |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/Blink5/Blink5.elf --ms 3000 --pins PA4,PA5,PA6,PA7,PA8,PB6 --out result.json
```
