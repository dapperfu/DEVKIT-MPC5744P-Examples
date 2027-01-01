# SIL report: Hello_World_PLL

**Result: PASS.** The red LED comes on, and PB6 (CLKOUT0) carries PLL0 / 10 = 16 MHz.

## Run

- Image: `Hello_World_PLL.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 14 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095

## Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PB6` | 125189 | 0.0000312 ms | 10.088 unknown, 10.088 high, 10.088 low, 10.088 high, 10.088 low … |
| `LED_RED` | 1 | - | 10.088 on |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/Hello_World_PLL/Hello_World_PLL.elf --ms 14 --pins PB6 --step-us 200 --out result.json
```
