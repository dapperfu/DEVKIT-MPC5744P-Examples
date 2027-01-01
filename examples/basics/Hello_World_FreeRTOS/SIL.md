# SIL report: Hello_World_FreeRTOS

**Result: PASS.** Three FreeRTOS tasks change red, green and blue every 2000, 1000 and 4000 ms, and PA0 to PA2 follow.

## Run

- Image: `Hello_World_FreeRTOS.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 9000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PA0` | 6 | 1999.999 ms | 49.328 high, 49.554 low, 2049.553 high, 4049.568 low, 6049.553 high … |
| `PA1` | 10 | 999.985 ms | 49.328 high, 49.566 low, 1049.551 high, 2049.566 low, 3049.551 high … |
| `PA2` | 4 | 4000 ms | 49.328 high, 49.542 low, 4049.555 high, 8049.555 low |
| `LED_RED` | 5 | 2000.007 ms | 49.554 on, 2049.553 off, 4049.568 on, 6049.553 off, 8049.568 on |
| `LED_GREEN` | 9 | 1000 ms | 49.566 on, 1049.551 off, 2049.566 on, 3049.551 off, 4049.581 on … |
| `LED_BLUE` | 3 | 4000.007 ms | 49.541 on, 4049.555 off, 8049.555 on |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/Hello_World_FreeRTOS/Hello_World_FreeRTOS.elf --ms 9000 --pins PA0,PA1,PA2 --out result.json
```
