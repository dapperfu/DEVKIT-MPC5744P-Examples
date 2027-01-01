# SIL reports: Rust examples, safety

One section per image of [`examples/rust/safety`](.), run like the [C examples](../../).

## SIL report: fccu

**Result: PASS.** SW1 injects the fake fault and red comes on; SW2 clears it and red goes off.

### Run

- Image: `rust/out/fccu.elf`, built by `make out/fccu.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 6 | 0.001925 ms | 10.087 on, 10.087 off, 1000.004 on, 1400.655 off, 1400.657 on … |

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/fccu.elf --ms 3000 --out result.json
```

## SIL report: flash_ecc_error_injection

**Result: PASS.** Key 2 makes a one-bit flash error, which is corrected and reported. Key 1 makes an uncorrectable one, which is reported with its address and ends in the machine check.

### Run

- Image: `rust/out/flash_ecc_error_injection.elf`, built by `make out/flash_ecc_error_injection.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 1500 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed
- Keys on the UART: `2` at 150 ms

### Observed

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

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/flash_ecc_error_injection.elf --ms 1500 --key 150=2 --out result.json
```

## SIL report: siul_register_protection

**Result: PASS.** The soft lock works: the write to the locked SIUL2_IFER0 is refused with a machine check. The program has no handler that returns from it, so its later steps do not run.

### Run

- Image: `rust/out/siul_register_protection.elf`, built by `make out/siul_register_protection.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 1500 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed
- Keys on the UART: `x` at 500 ms, `x` at 800 ms, `x` at 1100 ms

### Observed

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P SIUL register protection code example!
SIUL2 register lock is achieved by writing to registers in specific memory locations. Parallel SIUL2 register  … . These are also declared in main.c.
Press any key to continue.
The register SIUL2_IFER0 is softlocked with the value 0x11111111 by writing to the register SIUL2_REGLOCK_IFER0. This register mirrors SIUL2_IFER0.
Attempt is made to write 0x22222222 to SIUL2_IFER0.
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/siul_register_protection.elf --ms 1500 --key 500=x --key 800=x --key 1100=x --out result.json
```

## SIL report: xbic_dma

**Result: PASS.** The injected crossbar error of the DMA transfer is detected and reported.

### Run

- Image: `rust/out/xbic_dma.elf`, built by `make out/xbic_dma.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 1000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095
- Keys on the UART: `x` at 300 ms

### Observed

- The program names a master other than 5, the DMA. Whether the chip reports the same has to be seen on a board.

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P XBIC code example! XBIC is the crossbar integrity checker, which checks the co … ut on the slave side,and vice versa.
Press any key to continue...
DMA is configured to transfer PRAM to PRAM. XBIC is configured to inject an error for DMA-PRAM communication. DMA is master 5 (M5) and PRAM is slave 2 (S2).
DMA transfer of started.
An error was detected. Syndrome 0x00000000.
The master associated with the error is M0.
The slave associated with the error is S2.
The error was encountered at address 0x40001000.
Press any key to continue...
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/xbic_dma.elf --ms 1000 --key 300=x --out result.json
```
