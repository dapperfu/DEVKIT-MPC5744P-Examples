# SIL report: SPI_MPC5744P

**Result: PASS.** With the wires of the example, the master receives 0x1234 and the slave 0x5678.

## Run

- Image: `SPI_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 1000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095
- Wires: J1-12 to J5-3, J5-5 to J1-10, J1-8 to J5-1, J1-6 to J1-2
- Keys on the UART: `x` at 300 ms, `x` at 600 ms

## Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PA5` | 5 | 142.179 ms | 10.529 high, 316.143 low, 316.174 high, 600.501 low, 600.532 high |
| `PA6` | 65 | 0.001 ms | 10.529 low, 316.143 high, 316.144 low, 316.145 high, 316.146 low … |

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P SPI transfer code example!
SPI has not yet transferred. SPI slave (SPI_2) sends 0x00001234 and SPI master (SPI_1) sends 0x00005678
RecDataMaster is 0x00000000.
RecDataSlave is 0x00000000.
Press any key to continue.
SPI transfer has happened.
RecDataMaster is 0x00001234.
RecDataSlave is 0x00005678.
Press any key to continue.
RecDataMaster is 0x00001234.
RecDataSlave is 0x00005678.
Press any key to continue.
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/communication/SPI_MPC5744P/SPI_MPC5744P.elf --ms 1000 --pins PA5,PA6 --wire J1-12=J5-3 --wire J5-5=J1-10 --wire J1-8=J5-1 --wire J1-6=J1-2 --key 300=x --key 600=x --out result.json
```
