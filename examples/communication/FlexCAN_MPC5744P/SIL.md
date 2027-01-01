# SIL report: FlexCAN_MPC5744P

**Result: PASS.** FlexCAN_2 sends "Hello" to itself in loop-back, and the UART prints the received word.

## Run

- Image: `FlexCAN_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- Red toggles in the idle loop at the end of the program.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 32514 | 0.1775437 ms | 59.545 on, 106.481 off, 106.658 on, 106.659 off, 106.836 on … |

UART (LINFlexD_1, PD9):

```text
Welcome to the MPC5744P FlexCAN code example!
Before CAN transmission, RxDATA is empty.
After CAN transmission, RxData reads Hello.
MPC5744P CAN transmission test done.
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/communication/FlexCAN_MPC5744P/FlexCAN_MPC5744P.elf --ms 3000 --out result.json
```
