# SIL report: FreeRTOS_HIL_Demo_MPC5744P

**Result: PASS, with two tests left out.** 37 of 39 tests pass on the emulated board: 24 of the 26 tests of the board, and 13 of the host. HIL-SENT-001 and HIL-SENT-002 are left out, because the SENT receivers of the model have no pins.

## Image

- Flash file: [`FreeRTOS_HIL_Demo_MPC5744P.hex`](FreeRTOS_HIL_Demo_MPC5744P.hex) / [`FreeRTOS_HIL_Demo_MPC5744P.elf`](FreeRTOS_HIL_Demo_MPC5744P.elf), the committed image of this XCP-enabled project
- Simulator: QEMU emulator version 11.2.50 (powerpc-vle-qemu 11.2.50~git20261228.917dceb0f7), `-M devkit-mpc5744p`, `-icount shift=3` (8 ns per instruction), strict lockstep through the harness interface (`sil=`), 200 µs quantum
- Run: 2026-12-31, by [`sil/run_sil.py`](sil/run_sil.py) (`make test-sil`): six boards side by side, 80 s

## Virtual harness

[`sil/harness.py`](sil/harness.py) connects the pins as [`hardware/harness.csv`](hardware/harness.csv) says.

| Real | Here |
| --- | --- |
| Jumper wire | every edge repeated at the other end 200 µs later |
| RC filter | first-order model with 10.34 ms, 3.3 V |
| Strap, ground sense | net driven low |
| CAN buses | two virtual CAN interfaces in a private network namespace |
| UART jumper J3-14 to J3-16 | serial1 echoed, with J175 at 3-5+4-6 |

Differences from the board:

- `FAULT_ResponseLimit_us` is 1000 in place of 10: a fault crosses two wires of 200 µs. HIL-PWM-005 shows 400.2 µs, nearly all of it harness.
- The board model connects PB9, PB10 and PB11 to ADC_1 only. The harness sets the same inputs of ADC_0 over QMP. That the two agree exactly is therefore no evidence about the converters.
- No test judges `HIL_GroundVoltage_V` (PE7 on ADC_0 AN6). A pass says nothing about the analog path of that pin.
- The time of HIL-CAN-003 is not judged, only that no frame is lost.

## Measured

| Quantity | Value |
| --- | --- |
| System clock, from the PLL registers | 160 MHz |
| PWM frequency, 100 Hz to 20 kHz | at most 0.03 % off |
| PWM duty cycle, 5 % to 95 % | at most 0.005 points off |
| RC filter voltage, 5 % to 95 % | at most 4.2 mV off |
| RC time constant | 10.32 ms |
| Strap removed to stimuli off | 1.0 ms |
| 1 ms DAQ | 2000 samples, none missing |
| CAN against XCP waveform | 200 frames, all equal |
| Tick interrupts | about 250 a second in place of 1000 |
| Kernel tick against PIT_0 | 3760 ms and 3760 ms |
| Least stack left | 72 % |

## The tests can fail

With wires left out (`--without`) the tests that need them failed, and only the others passed: A3 (PWM), C2 (GPIO) and H2 (fault) failed all 11 GPIO, PWM and eTimer tests, D2 (RC filter) the ADC tests that ran, F1 the three UART loopback tests.
