# SIL report: eTimer_Freq_Measurement_MPC5744P

**Result: PASS.** A signal of 1 kHz on J5-3 is measured as 1000.0000 Hz with a duty cycle of 50.0 %.

## Run

- Image: `eTimer_Freq_Measurement_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3500 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095
- Keys on the UART: `x` at 300 ms, `x` at 1600 ms
- Signals: square wave of 1000 us into J5-3

## Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 3 | 823.605 ms | 10.18 on, 303.503 off, 1657.39 on |

UART (LINFlexD_1, PD9):

```text
eTimer - wide frequency measurement
Connect periodic pulse signal to the eTimer0 channel1 input
J5_3 on the XDEVKIT-MPC5744P EVB
press any key to continue...
press any key to continue...
Period = 1000000.00 ns
Freq = 1000.0000Hz
PulseH = 500000.00 ns
PulseL = 500000.00 ns
Duty = 50.0%
press any key to continue...
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/timers/eTimer_Freq_Measurement_MPC5744P/eTimer_Freq_Measurement_MPC5744P.elf --ms 3500 --key 300=x --key 1600=x --signal J5-3=1000 --out result.json
```
