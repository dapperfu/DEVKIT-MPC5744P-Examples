# SIL report: Fault_Manager_MPC5744P

**Result: PASS.** The potentiometer out of its range is confirmed as a fault, the manager goes to limp home, and the state goes out on CAN and UART.

## Run

- Image: `Fault_Manager_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- `make sil-test` also checks clearing, healing and XCP: 26 checks pass.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 3 | 650 ms | 607.79 on, 1017.824 off, 1907.79 on |
| `LED_BLUE` | 4 | 489.988 ms | 117.802 on, 607.79 off, 1017.824 on, 1907.79 off |

| CAN frame | Count | Median period | First data |
| --- | ---: | ---: | --- |
| `0x150` | 29 | 100 ms | `100000` |
| `0x151` | 29 | 100 ms | `01030000000000` |

UART (LINFlexD_1, PD9):

```text
Fault_Manager_MPC5744P: CAN 0x150 and 0x151, XCP on CAN 0x7E0/0x7E1
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=0 sw2=0 pot=0 red=1 green=0 blue=0 state=limp inject=0 raw=0 value=1000 low=13 high=0 count=1
sw1=0 sw2=0 pot=0 red=1 green=0 blue=0 state=limp inject=0 raw=0 value=1000 low=13 high=0 count=1
sw1=0 sw2=0 pot=0 red=1 green=0 blue=0 state=limp inject=0 raw=0 value=1000 low=13 high=0 count=1
sw1=0 sw2=0 pot=0 red=1 green=0 blue=0 state=limp inject=0 raw=0 value=1000 low=13 high=0 count=1
sw1=1 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=1 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=0 raw=0 value=0 low=3 high=0 count=0
sw1=0 sw2=1 pot=0 red=0 green=0 blue=1 state=pending inject=1 raw=4095 value=0 low=2 high=3 count=0
sw1=0 sw2=1 pot=0 red=0 green=0 blue=1 state=pending inject=1 raw=4095 value=0 low=2 high=3 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=1 raw=4095 value=0 low=2 high=3 count=0
sw1=0 sw2=0 pot=0 red=0 green=0 blue=1 state=pending inject=1 raw=4095 value=0 low=2 high=3 count=0
sw1=0 sw2=0 pot=4095 red=0 green=0 blue=1 state=pending inject=1 raw=4095 value=0 low=0 high=3 count=0
sw1=0 sw2=0 pot=4095 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=4095 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=4095 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=2048 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=2048 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=2048 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=2048 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=2048 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=2048 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=2048 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
sw1=0 sw2=0 pot=2048 red=1 green=0 blue=0 state=limp inject=1 raw=4095 value=1000 low=0 high=13 count=1
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/applications/Fault_Manager_MPC5744P/Fault_Manager_MPC5744P.elf --ms 3000 --out result.json
```
