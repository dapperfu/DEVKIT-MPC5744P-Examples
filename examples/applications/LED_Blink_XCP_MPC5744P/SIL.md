# SIL report: LED_Blink_XCP_MPC5744P

**Result: PASS.** Red, green and blue change every 250, 500 and 1000 ms; the sine, square and sawtooth wave go out on CAN at 1 Hz and at the frequencies set over XCP.

## Run

- Image: `LED_Blink_XCP_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.0, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- `make sil-test` also checks XCP with calibration and DAQ, and the period and shape of each wave at 1 Hz and at 2, 5 and 4 Hz: 42 checks pass.
- CAN message 0x170 (`WAVEFORMS`): 292 frames, every 10 ms from 80.9 ms. The first is `00002710d8f0`: sine 0, square 1, sawtooth -1.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 11 | 250 ms | 330.659 on, 580.660 off, 830.659 on, 1080.660 off, 1330.659 on … |
| `LED_GREEN` | 5 | 500 ms | 580.660 on, 1080.660 off, 1580.660 on, 2080.660 off, 2580.660 on |
| `LED_BLUE` | 2 | 1000 ms | 1080.660 on, 2080.660 off |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/applications/LED_Blink_XCP_MPC5744P/LED_Blink_XCP_MPC5744P.elf --ms 3000 --out result.json
```
