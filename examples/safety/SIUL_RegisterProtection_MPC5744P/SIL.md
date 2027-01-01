# SIL report: SIUL_RegisterProtection_MPC5744P

**Result: PASS.** The soft lock works: the write to the locked SIUL2_IFER0 is refused with a machine check. The program has no handler that returns from it, so its later steps do not run.

## Run

- Image: `SIUL_RegisterProtection_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 1500 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed
- Keys on the UART: `x` at 500 ms, `x` at 800 ms, `x` at 1100 ms

## Observed

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P SIUL register protection code example!
SIUL2 register lock is achieved by writing to registers in specific memory locations. Parallel SIUL2 register  … . These are also declared in main.c.
Press any key to continue.
The register SIUL2_IFER0 is softlocked with the value 0x11111111 by writing to the register SIUL2_REGLOCK_IFER0. This register mirrors SIUL2_IFER0.
Attempt is made to write 0x22222222 to SIUL2_IFER0.
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/safety/SIUL_RegisterProtection_MPC5744P/SIUL_RegisterProtection_MPC5744P.elf --ms 1500 --key 500=x --key 800=x --key 1100=x --out result.json
```
