# SIL report: LINFlexD_LIN_Master_MPC5744P

**Result: PASS.** With the slave example on a second board, both frames are exchanged.

## Run

- Image: `LINFlexD_LIN_Master_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- A LIN frame needs both boards: [`tests/lin_pair.py`](../../../tests/lin_pair.py) runs the master and the slave with one bus between them. The master sends "Hello" and the slave has it; the master asks for a word and gets "World".

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P LIN Master code example!
The LIN Master receive buffer is 0x00000000.
Press any key to continue...
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/communication/LINFlexD_LIN_Master_MPC5744P/LINFlexD_LIN_Master_MPC5744P.elf --ms 3000 --out result.json
```

```bash
python3 tests/lin_pair.py examples/communication/LINFlexD_LIN_Master_MPC5744P/LINFlexD_LIN_Master_MPC5744P.elf examples/communication/LINFlexD_LIN_Slave_MPC5744P/LINFlexD_LIN_Slave_MPC5744P.elf 700
```
