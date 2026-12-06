# Benchmark_MPC5744P

Times integer and floating-point operations on the DEVKIT-MPC5744P and writes one line per operation to the serial port. Single-precision arithmetic is timed twice in one program: with the embedded floating-point instructions of the core (`hard`) and with library calls (`soft`).

- [description.txt](description.txt): the operations, the output format, the build variables and how the timing works
- [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md): the results measured on the board, for every optimisation level of clang

## Build and run

```bash
make
```

```bash
make flash
```

The table appears on the OpenSDA serial port at 19200 baud, 8N1, and repeats. `make OPT=s` selects another optimisation level and `make TOOLCHAIN=gcc` builds with NXP GCC.

## Results in brief

At `-O2` with LLVM, per loop iteration at 160 MHz:

| operation | hard | soft |
|---|---:|---:|
| `f32_add` | 100.0 ns | 2150.1 ns |
| `f32_sub` | 100.0 ns | 2450.2 ns |
| `f32_mul` | 100.0 ns | 975.1 ns |
| `f32_div` | 175.0 ns | 1450.1 ns |
| `f32_cmp` | 175.0 ns | 337.5 ns |
| `f32_from_s32` | 100.0 ns | 600.0 ns |
| `f32_to_s32` | 112.5 ns | 375.0 ns |

The times include the loop (87.5 ns hard, 100.0 ns soft). [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md) has every operation at `-O0`, `-O1`, `-O2`, `-O3`, `-Os`, `-Og`, `-Oz` and `-Ofast`, and says how the results were taken.
