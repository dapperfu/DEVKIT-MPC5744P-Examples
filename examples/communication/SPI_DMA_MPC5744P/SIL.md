# SIL report: SPI_DMA_MPC5744P

**Result: PASS.** With the wires of the example, DMA and SPI move the whole buffer: the receive buffer holds 0 to 255.

## Run

- Image: `SPI_DMA_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 7000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095
- Wires: J1-12 to J5-3, J5-5 to J1-10, J1-8 to J5-1, J1-6 to J1-2
- Keys on the UART: `x` at 2000 ms, `x` at 4200 ms

## Observed

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P SPI-DMA code example!
TransmitBuffer's contents are:
0x00010000, 0x00010001, 0x00010002, 0x00010003, 0x00010004, 0x00010005, 0x00010006, 0x00010007, 0x00010008, 0x … , 0x000100FD, 0x000100FE, 0x080100FF
Press any key to continue.
ReceiveBuffer's contents are:
0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x … , 0x00000000, 0x00000000, 0x00000000
Press any key to continue.
SPI has transferred.
ReceiveBuffer's contents are:
0x00000000, 0x00000001, 0x00000002, 0x00000003, 0x00000004, 0x00000005, 0x00000006, 0x00000007, 0x00000008, 0x … , 0x000000FD, 0x000000FE, 0x000000FF
End of MPC5744P SPI_DMA test.
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/communication/SPI_DMA_MPC5744P/SPI_DMA_MPC5744P.elf --ms 7000 --wire J1-12=J5-3 --wire J5-5=J1-10 --wire J1-8=J5-1 --wire J1-6=J1-2 --key 2000=x --key 4200=x --out result.json
```
