# SIL: results and what blocks them

Every example image runs on the emulator [e200-rs](https://github.com/dapperfu/e200-emu-rs). It models the DEVKIT-MPC5744P with its pins, buttons, LEDs, potentiometer and CAN, and stops at everything it does not model. Each example's `SIL.md` has its run.

Survey of 2027-01-01 with `e200-sim` 0.1.2 by [`tests/sil_survey.py`](tests/sil_survey.py), and [`tests/lin_pair.py`](tests/lin_pair.py) for the two LIN examples.

## Results

| Result | C images | Rust images |
| --- | --- | --- |
| PASS | all others | all others |
| PARTIAL | LP_STOP (B3) | lp_stop (B3) |
| BLOCKED | SGEN_FlexPWM (B1), TSENS (B2) | sgen_flexpwm (B1), tsens (B2) |

`FreeRTOS_HIL_Demo_MPC5744P` passes without its two SENT tests (B4).

## Blocking peripherals

| ID | Peripheral | What is missing |
| --- | --- | --- |
| <a id="b1"></a>B1 | SGEN_0 | The voltage of the sine wave output. The emulator stops when the program turns the generator on. |
| <a id="b2"></a>B2 | TSENS, ADC_0 channel 10 | The temperature sensors and the band gap as ADC inputs, and the calibration words in the test flash. |
| <a id="b3"></a>B3 | STOP0 | The PIT interrupt does not wake the core from STOP0. NMI_B does. The example names an erratum of the chip here, so a board has to decide. |
| <a id="b4"></a>B4 | SENT | The receivers. |

## Limits that block no example

- **CAN:** every frame is acknowledged, and there is no transceiver. A missing node, error frames and bus-off need a board.
- **Time:** instruction timing is not the timing of the chip. See the [benchmark](examples/applications/Benchmark_MPC5744P/BENCHMARK_RESULTS.md#on-e200-rs).
- **No comparison with hardware:** the models follow NXP's manuals. A pass here is no pass on a board.
- **Boot header:** the LLVM IR example `RGB_LED_Blink` has none, so the boot ROM would not start it. Its run begins at the ELF entry point.
