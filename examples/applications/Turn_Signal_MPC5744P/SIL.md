# SIL report: Turn_Signal_MPC5744P

**Result: PASS.** The buttons work the stalk, the potentiometer sets the flash period, and the state goes out on CAN and UART.

## Run

- Image: `Turn_Signal_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- `make sil-test` also checks lane change, hazard lights and XCP: 33 checks pass.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 2 | 400 ms | 1016.75 on, 1416.75 off |
| `LED_GREEN` | 2 | 900.023 ms | 116.727 on, 1016.75 off |
| `LED_BLUE` | 7 | 180 ms | 1416.75 on, 1806.716 off, 1916.749 on, 2166.716 off, 2206.717 on … |

| CAN frame | Count | Median period | First data |
| --- | ---: | ---: | --- |
| `0x140` | 29 | 100 ms | `080000` |
| `0x141` | 29 | 100 ms | `000003e800` |

UART (LINFlexD_1, PD9):

```text
Turn_Signal_MPC5744P: CAN 0x140 and 0x141, XCP on CAN 0x7E0/0x7E1
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=1 blue=0 mode=off lane=0 left=0 period=1000 count=0
sw1=1 sw2=0 pot=0 red=1 green=0 blue=0 mode=left lane=0 left=0 period=1000 count=0
sw1=1 sw2=0 pot=0 red=1 green=0 blue=0 mode=left lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=1 green=0 blue=0 mode=left lane=1 left=3 period=1000 count=0
sw1=0 sw2=0 pot=0 red=1 green=0 blue=0 mode=left lane=1 left=3 period=1000 count=0
sw1=0 sw2=1 pot=0 red=0 green=0 blue=1 mode=right lane=0 left=0 period=1000 count=0
sw1=0 sw2=1 pot=0 red=0 green=0 blue=1 mode=right lane=0 left=0 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 mode=right lane=1 left=3 period=1000 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 mode=right lane=1 left=3 period=1000 count=0
sw1=0 sw2=0 pot=4095 red=0 green=0 blue=0 mode=right lane=1 left=3 period=500 count=0
sw1=0 sw2=0 pot=4095 red=0 green=0 blue=1 mode=right lane=1 left=2 period=500 count=1
sw1=0 sw2=0 pot=4095 red=0 green=0 blue=1 mode=right lane=1 left=2 period=500 count=1
sw1=0 sw2=0 pot=4095 red=0 green=0 blue=1 mode=right lane=1 left=2 period=500 count=1
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=1 mode=right lane=1 left=2 period=750 count=1
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=0 mode=right lane=1 left=2 period=750 count=1
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=0 mode=right lane=1 left=2 period=750 count=1
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=0 mode=right lane=1 left=2 period=750 count=1
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=0 mode=right lane=1 left=2 period=750 count=1
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=1 mode=right lane=1 left=1 period=750 count=2
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=1 mode=right lane=1 left=1 period=750 count=2
sw1=0 sw2=0 pot=2048 red=0 green=0 blue=1 mode=right lane=1 left=1 period=750 count=2
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/applications/Turn_Signal_MPC5744P/Turn_Signal_MPC5744P.elf --ms 3000 --out result.json
```
