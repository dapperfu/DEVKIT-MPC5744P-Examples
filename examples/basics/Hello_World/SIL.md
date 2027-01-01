# SIL report: Hello_World

**Result: PASS.** The red LED comes on and stays on, and PB6 (CLKOUT0) carries IRCOSC / 10 = 1.6 MHz.

## Run

- Image: `Hello_World.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 14 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095

## Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PB6` | 14511 | 0.0003125 ms | 9.466 unknown, 9.466 high, 9.466 low, 9.466 high, 9.467 low … |
| `LED_RED` | 1 | - | 9.464 on |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/Hello_World/Hello_World.elf --ms 14 --pins PB6 --step-us 200 --out result.json
```
