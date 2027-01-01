# SIL report: 20Square

**Result: PASS.** Ten FlexPWM waves and ten GPIO waves leave the pins with the right rates, red beats at 1 Hz and blue follows the potentiometer.

## Run

- Image: `20Square.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- The test of the example (`make sil-test`) checks the twenty waves at the pins: every PWM period is exact, and the GPIOs count in binary. Both of its tests pass.
- This survey records the LEDs only, because the waves have millions of edges.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 12 | 70.001 ms | 55.758 on, 125.759 off, 305.759 on, 375.759 off, 1055.76 on … |
| `LED_BLUE` | 159 | 5 ms | 1805.761 on, 2210.76 off, 2215.761 on, 2220.76 off, 2225.76 on … |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/applications/20Square/20Square.elf --ms 3000 --out result.json
```
