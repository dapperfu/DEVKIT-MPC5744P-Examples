# SIL report: RGB_LED_Blink (LLVM IR)

**Result: PASS.** Red, green and blue change every 1000, 500 and 250 ms.

## Run

- Image: `RGB_LED_Blink.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- The ELF has no boot header, so the boot ROM would not start it. The run begins at the ELF entry point, as a debugger does.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 3 | 1000.001 ms | 10.071 on, 1010.072 off, 2010.072 on |
| `LED_GREEN` | 6 | 500 ms | 10.071 on, 510.072 off, 1010.072 on, 1510.072 off, 2010.072 on … |
| `LED_BLUE` | 12 | 250 ms | 10.071 on, 260.072 off, 510.072 on, 760.072 off, 1010.072 on … |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/llvm-ir/RGB_LED_Blink/RGB_LED_Blink.elf --ms 3000 --boot entry --out result.json
```
