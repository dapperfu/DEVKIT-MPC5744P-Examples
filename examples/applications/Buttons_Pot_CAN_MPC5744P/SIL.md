# SIL report: Buttons_Pot_CAN_MPC5744P

**Result: PASS.** SW1 toggles blue, SW2 toggles red, the potentiometer dims green, and CAN 0x120 carries all of it every 10 ms.

## Run

- Image: `Buttons_Pot_CAN_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 1 | - | 1411.056 on |
| `LED_GREEN` | 158 | 5 ms | 1811.051 on, 2216.05 off, 2221.051 on, 2226.05 off, 2231.051 on … |
| `LED_BLUE` | 1 | - | 1011.056 on |

| CAN frame | Count | Median period | First data |
| --- | ---: | ---: | --- |
| `0x120` | 296 | 10 ms | `00000000` |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/applications/Buttons_Pot_CAN_MPC5744P/Buttons_Pot_CAN_MPC5744P.elf --ms 3000 --out result.json
```
