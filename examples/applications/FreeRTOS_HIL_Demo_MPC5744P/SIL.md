# SIL report: FreeRTOS_HIL_Demo_MPC5744P

**Result: PASS, with two tests left out.** 37 of 39 tests pass on the emulated board: 24 of the 26 tests of the board, and all 13 of the host. HIL-SENT-001 and HIL-SENT-002 are left out, because e200-rs has no SENT receiver.

## Image

- Flash file: [`FreeRTOS_HIL_Demo_MPC5744P.hex`](FreeRTOS_HIL_Demo_MPC5744P.hex) / [`FreeRTOS_HIL_Demo_MPC5744P.elf`](FreeRTOS_HIL_Demo_MPC5744P.elf), the committed image of this XCP-enabled project
- Simulator: [e200-rs](https://github.com/dapperfu/e200-emu-rs) 0.1.2 (bff650d), board DEVKIT-MPC5744P, `--timing instruction-timed`, strict
- Run: 2026-12-31, by [`sil/run_sil.py`](sil/run_sil.py) (`make test-sil`): six boards side by side, 30 s. A second run gave the same values

## Harness

[`sil/harness.py`](sil/harness.py) gives e200-rs the wires of [`hardware/harness.csv`](hardware/harness.csv). The tests wait on the clock of the emulator, so the load of the computer does not matter.

| Real | Here |
| --- | --- |
| Jumper wire, UART loopback | net of e200-rs |
| Strap, ground sense | driven low |
| RC filter | first-order model with 10.34 ms, 3.3 V, set every 200 µs |
| CAN buses | the two CAN networks of e200-rs |
| OpenSDA serial port | levels on PB2 and PB3, bit by bit |

Voltage drops and edges of the real wiring are not modelled here. [`spice/`](spice/README.md) runs the same ELF file against a circuit of the board and the harness, for chosen tests: it is too slow for all of them.

## Measured

| Quantity | Value |
| --- | --- |
| PWM frequency, 100 Hz to 20 kHz | less than 0.001 % off |
| PWM duty cycle, 5 % to 95 % | less than 0.001 points off |
| PWM off after a fault | 1.7 µs |
| RC filter voltage, 5 % to 95 % | at most 3.0 mV off |
| RC time constant | 10.33 ms |
| Strap removed to stimuli off | 1.0 ms |
| CAN gateway round trip, 99th percentile | 1.5 ms |
| 1 ms DAQ | 2000 samples, none missing |
| CAN against XCP waveform | 200 frames, all equal |
| Least stack left | 72 % |

No test judges `HIL_GroundVoltage_V`. With the circuit of `spice/` it followed the pin: 0 V on ground, 0.998 V with 1.0 V on J1-14.

## The tests can fail

With wires left out (`--without`) the tests that need them failed:

| Left out | Failed |
| --- | --- |
| A3 (PWM), C2 (GPIO), H2 (fault) | all 11 GPIO, PWM and eTimer tests |
| D2 (RC filter) | HIL-ADC-004, HIL-ADC-001 |
| F1 (UART loopback) | all three loopback tests |
| B1 (strap) | the board does not arm |
