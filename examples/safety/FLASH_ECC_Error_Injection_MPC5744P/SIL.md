# SIL report: FLASH_ECC_Error_Injection_MPC5744P

**Result: PASS.** Key 2 makes a one-bit flash error, which is corrected and reported. Key 1 makes an uncorrectable one, which is reported with its address and ends in the machine check.

## Run

- Image: `FLASH_ECC_Error_Injection_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 1500 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed
- Keys on the UART: `2` at 150 ms

## Observed

- The run below is key 2. With `--key 150=1` the last line is "It is non-correctable error at address 0x011C0000".

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
ECC error injection example
Press '1' to generate noncorrectable error or '2' to generate 1-bit error.
FLASH ECC error found
It is correctable error at address 0x011C0000
Single bit errors ignored
End of MPC5744P ECC error test.
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/safety/FLASH_ECC_Error_Injection_MPC5744P/FLASH_ECC_Error_Injection_MPC5744P.elf --ms 1500 --key 150=2 --out result.json
```
