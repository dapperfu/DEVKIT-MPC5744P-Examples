# SIL report: SGEN_FlexPWM_MPC5744P

**Result: BLOCKED.** The clocks start, then the emulator stops where the program turns on the sine wave generator: e200-rs has no voltage for its output. The PWM that follows the sine is not reached.

## Run

- Image: `SGEN_FlexPWM_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, and this run stopped.
- Length: 10 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095

## Where it stopped

```text
the emulator stopped at 0.010092 s: {'reason': 'unsupported', 'message': 'dut: SGEN_0: SGEN output voltage; the wave is available as data only (core 0 at PC 0x01002DCC, time 10091682500 ps)'}
```

## Observed

No LED or recorded pin changed.

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/analog/SGEN_FlexPWM_MPC5744P/SGEN_FlexPWM_MPC5744P.elf --ms 3000 --out result.json
```
