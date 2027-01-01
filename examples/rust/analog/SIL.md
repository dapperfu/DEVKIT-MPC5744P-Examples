# SIL reports: Rust examples, analog

One section per image of [`examples/rust/analog`](.), run like the [C examples](../../).

## SIL report: adc

**Result: PASS.** ADC_1 converts the potentiometer and the LED shows bits 11, 10 and 9 of the result, low = on.

### Run

- Image: `rust/out/adc.elf`, built by `make out/adc.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 4 | 29.956 ms | 10.077 on, 10.077 off, 40.033 on, 1800.003 off |
| `LED_GREEN` | 5 | 214.979 ms | 10.077 on, 10.077 off, 40.033 on, 1800.003 off, 2200.004 on |
| `LED_BLUE` | 5 | 214.979 ms | 10.077 on, 10.077 off, 40.033 on, 1800.003 off, 2200.004 on |

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/adc.elf --ms 3000 --out result.json
```

## SIL report: sgen_flexpwm

**Result: BLOCKED.** The clocks start, then the emulator stops where the program turns on the sine wave generator: e200-rs has no voltage for its output. The PWM that follows the sine is not reached.

### Run

- Image: `rust/out/sgen_flexpwm.elf`, built by `make out/sgen_flexpwm.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, and this run stopped.
- Length: 10 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095

### Where it stopped

```text
the emulator stopped at 0.010078 s: {'reason': 'unsupported', 'message': 'dut: SGEN_0: SGEN output voltage; the wave is available as data only (core 0 at PC 0x010032D4, time 10078082500 ps)'}
```

### Observed

No LED or recorded pin changed.

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/sgen_flexpwm.elf --ms 3000 --out result.json
```

## SIL report: tsens

**Result: BLOCKED.** The program starts, reads the calibration words and then converts channel 10 of ADC_0. e200-rs has no temperature sensor or band gap behind it and stops.

### Run

- Image: `rust/out/tsens.elf`, built by `make out/tsens.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, and this run stopped.
- Length: 370 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095
- Keys on the UART: `x` at 200 ms

### Where it stopped

```text
the emulator stopped at 0.372531 s: {'reason': 'unsupported', 'message': 'dut: ADC_0: ADC converts channel 10, which nothing drives (core 0 at PC 0x010038E2, time 372530772500 ps)'}
```

### Observed

- The calibration words read as -1: the emulator has no calibrated test flash.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 1 | - | 10.818 on |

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
[K3 * Vbg_code * 2^2 + K4 * TSENS_code] * 2^-1
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/tsens.elf --ms 800 --key 200=x --out result.json
```
