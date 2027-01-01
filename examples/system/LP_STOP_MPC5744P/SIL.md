# SIL report: LP_STOP_MPC5744P

**Result: PARTIAL.** The program enters STOP0 with red on, and a falling edge on NMI_B wakes it: red goes off. The one-second PIT interrupt, which should wake it too, does not do so here.

## Run

- Image: `LP_STOP_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095
- Pulses: NMI_B low for 5 ms at 1500 ms

## Observed

- The description names an erratum: on the chip the internal wake-up sometimes fails as well. Only a board can tell.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 4 | 0.0051875 ms | 10.098 on, 10.101 off, 10.106 on, 1500.005 off |
| `LED_GREEN` | 3 | 1276.205 ms | 10.1 on, 10.101 off, 2562.509 on |
| `LED_BLUE` | 2 | 0.0013125 ms | 10.1 on, 10.102 off |

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/system/LP_STOP_MPC5744P/LP_STOP_MPC5744P.elf --ms 3000 --pulse NMI_B=1500 --out result.json
```
