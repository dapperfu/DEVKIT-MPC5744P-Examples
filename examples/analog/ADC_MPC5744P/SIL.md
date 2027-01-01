# SIL report: ADC_MPC5744P

**Result: PASS.** ADC_1 converts the potentiometer and the LED shows bits 11, 10 and 9 of the result, low = on.

## Run

- Image: `ADC_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 4 | 29.958 ms | 10.107 on, 10.107 off, 40.065 on, 1800.003 off |
| `LED_GREEN` | 5 | 214.98 ms | 10.107 on, 10.107 off, 40.065 on, 1800.004 off, 2200.004 on |
| `LED_BLUE` | 5 | 214.98 ms | 10.107 on, 10.107 off, 40.065 on, 1800.004 off, 2200.005 on |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/analog/ADC_MPC5744P/ADC_MPC5744P.elf --ms 3000 --out result.json
```
