# SIL report: XBIC_DMA_MPC5744P

**Result: PASS.** The injected crossbar error of the DMA transfer is detected and reported.

## Run

- Image: `XBIC_DMA_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 1000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095
- Keys on the UART: `x` at 300 ms

## Observed

- The program names a master other than 5, the DMA. Whether the chip reports the same has to be seen on a board.

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P XBIC code example! XBIC is the crossbar integrity checker, which checks the co … ut on the slave side,and vice versa.
Press any key to continue...
DMA is configured to transfer PRAM to PRAM. XBIC is configured to inject an error for DMA-PRAM communication. DMA is master 5 (M5) and PRAM is slave 2 (S2).
DMA transfer of started.
An error was detected. Syndrome 0x00000000.
The master associated with the error is M2.
The slave associated with the error is S2.
The error was encountered at address 0x40001000.
Press any key to continue...
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/safety/XBIC_DMA_MPC5744P/XBIC_DMA_MPC5744P.elf --ms 1000 --key 300=x --out result.json
```
