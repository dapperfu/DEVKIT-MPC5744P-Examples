# SIL report: TSENS_MPC5744P

**Result: BLOCKED.** The program starts, reads the calibration words and then converts channel 10 of ADC_0. e200-rs has no temperature sensor or band gap behind it and stops.

## Run

- Image: `TSENS_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, and this run stopped.
- Length: 370 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095
- Keys on the UART: `x` at 200 ms

## Where it stopped

```text
the emulator stopped at 0.372657 s: {'reason': 'unsupported', 'message': 'dut: ADC_0: ADC converts channel 10, which nothing drives (core 0 at PC 0x01003F8C, time 372657147500 ps)'}
```

## Observed

- The calibration words read as -1: the emulator has no calibrated test flash.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 1 | - | 11.79 on |

UART (LINFlexD_1, PD9):

```text
TSENS0/TSENS1 temperature measurement.
Press any key to continue...
Calibration constants read from Test Flash
TSENS0 				 TSENS1
K1 = -1			 K1 = -1
K2 = -1			 K2 = -1
K3 = -1			 K3 = -1
K4 = -1			 K4 = -1
K1 * Vbg_code * 2^-1 + K2 * TSENS_code * 2^3
T = ---------------------------------------------- / 4 - 273.15 [degC]
[K3 * Vbg_code * 2^2 + K4 * TSENS_code] * 2^-
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/analog/TSENS_MPC5744P/TSENS_MPC5744P.elf --ms 800 --key 200=x --out result.json
```
