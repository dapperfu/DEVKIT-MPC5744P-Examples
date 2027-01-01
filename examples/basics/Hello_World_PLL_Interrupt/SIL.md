# SIL report: Hello_World_PLL_Interrupt

**Result: PASS.** Three PIT interrupts toggle red, green and blue every 1000, 500 and 250 ms, and the software interrupt toggles PA0.

## Run

- Image: `Hello_World_PLL_Interrupt.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 9000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PA0` | 4 | 4000 ms | 10.095 low, 10.095 high, 4010.099 low, 8010.099 high |
| `LED_RED` | 10 | 1000 ms | 10.094 on, 10.094 off, 1010.098 on, 2010.098 off, 3010.098 on … |
| `LED_GREEN` | 19 | 500 ms | 10.094 on, 10.094 off, 510.1 on, 1010.101 off, 1510.1 on … |
| `LED_BLUE` | 37 | 250 ms | 10.095 on, 10.095 off, 260.099 on, 510.099 off, 760.099 on … |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/basics/Hello_World_PLL_Interrupt/Hello_World_PLL_Interrupt.elf --ms 9000 --pins PA0 --out result.json
```
