# SIL report: FreeRTOS_XCP_MPC5744P

**Result: PASS.** The counter goes out on UART and CAN 0x100 every second, and the potentiometer on 0x101 every 100 ms.

## Run

- Image: `FreeRTOS_XCP_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- `make sil-test` also checks XCP: 9 checks pass.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 2 | 400 ms | 1836.609 on, 2236.609 off |
| `LED_GREEN` | 2 | 400 ms | 1836.609 on, 2236.609 off |
| `LED_BLUE` | 1 | - | 1836.609 on |

| CAN frame | Count | Median period | First data |
| --- | ---: | ---: | --- |
| `0x100` | 3 | 999.994 ms | `00` |
| `0x101` | 29 | 100 ms | `000000` |

UART (LINFlexD_1, PD9):

```text
FreeRTOS_XCP_MPC5744P: counter on UART and CAN 0x100, ADC on CAN 0x101, XCP on CAN 0x7E0/0x7E1
counter=0
counter=1
counter=2
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/applications/FreeRTOS_XCP_MPC5744P/FreeRTOS_XCP_MPC5744P.elf --ms 3000 --out result.json
```
