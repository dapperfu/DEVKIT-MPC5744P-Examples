# SIL report: Benchmark_MPC5744P

**Result: PASS.** The benchmark runs and writes its table to the UART. The times are those of the emulator, not of the board.

## Run

- Image: `Benchmark_MPC5744P.elf`, built by `make` with LLVM
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

## Observed

- A complete run with `TARGET_MS=20` is in [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md).

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Benchmark_MPC5744P run 1: toolchain=llvm opt=O2 target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native    5333138    1000008    187508  0xB2D05E07
base_u64      native    2539579    1000007    393769  0x88888888
```

## Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf examples/applications/Benchmark_MPC5744P/Benchmark_MPC5744P.elf --ms 3000 --out result.json
```
