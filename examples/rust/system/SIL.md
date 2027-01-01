# SIL reports: Rust examples, system

One section per image of [`examples/rust/system`](.), run like the [C examples](../../).

## SIL report: lp_stop

**Result: PARTIAL.** The program enters STOP0 with red on, and a falling edge on NMI_B wakes it: red goes off. The one-second PIT interrupt, which should wake it too, does not do so here.

### Run

- Image: `rust/out/lp_stop.elf`, built by `make out/lp_stop.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095
- Pulses: NMI_B low for 5 ms at 1500 ms

### Observed

- The description names an erratum: on the chip the internal wake-up sometimes fails as well. Only a board can tell.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 4 | 0.0073125 ms | 10.088 on, 10.089 off, 10.097 on, 1500.001 off |
| `LED_GREEN` | 3 | 1244.958 ms | 10.088 on, 10.09 off, 2500.004 on |
| `LED_BLUE` | 2 | 0.000875 ms | 10.089 on, 10.09 off |

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/lp_stop.elf --ms 3000 --pulse NMI_B=1500 --out result.json
```

## SIL report: edma

**Result: PASS.** The DMA copies "Hello World" to the destination.

### Run

- Image: `rust/out/edma.elf`, built by `make out/edma.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 13 | 0.0003437 ms | 10.157 on, 10.157 off, 85.221 on, 85.221 off, 85.221 on … |

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P eDMA code example!
Before eDMA transmission, TCD0_SourceData reads Hello World
TCD0_Destination is empty.
After eDMA transmission, TCD0_SourceData reads Hello World
TCD0_Destination reads Hello World
.
End of MPC5744P eDMA test.
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/edma.elf --ms 3000 --out result.json
```
