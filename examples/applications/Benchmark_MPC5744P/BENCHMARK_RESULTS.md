# Benchmark_MPC5744P: results on the board

Time of integer and floating-point operations on the DEVKIT-MPC5744P, for every optimisation level of clang. Single-precision operations are timed twice in each image: with the embedded floating-point instructions of the core (`hard`) and with calls to the compiler-rt library (`soft`). [description.txt](description.txt) says what each line times.

## Test conditions

| | |
|---|---|
| Date | 2026-12-05 |
| Board | DEVKIT-MPC5744P, MPC5744P (e200z4251n3 core), 160 MHz PLL from the 40 MHz crystal |
| Toolchain | LLVM: `powerpc-unknown-eabi-clang` 24.0.0git (0630b6fb), ld.lld, compiler-rt |
| Build | `make OPT=<level>` with `TOOLCHAIN=llvm`, `TARGET_MS=1000`; VLE code, running from flash |
| Levels | `-O0`, `-O1`, `-O2`, `-O3`, `-Os`, `-Og`, `-Oz`, `-Ofast` |
| Runs | one run (run 1 after reset) per level |
| Not tested | NXP GCC (`TOOLCHAIN=gcc`): not installed on the test machine |

All times are nanoseconds per iteration of the benchmark loop (`ps_per_op` / 1000). One iteration is two volatile reads, the operation and one volatile write, so every time includes the loop; the `base_` lines are the loop alone. One clock cycle at 160 MHz is 6.25 ns.

## Single precision: hard against soft

Time per iteration, loop included.

| operation | impl | -O0 | -O1 | -O2 | -O3 | -Os | -Og | -Oz | -Ofast |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `base_f32` | hard | 175.0 | 100.0 | 87.5 | 100.0 | 87.5 | 87.5 | 87.5 | 87.5 |
| `base_f32` | soft | 181.3 | 87.5 | 100.0 | 87.5 | 100.0 | 100.0 | 87.5 | 100.0 |
| `f32_add` | hard | 200.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `f32_add` | soft | 2312.8 | 2150.2 | 2150.1 | 2250.1 | 2150.2 | 2162.7 | 2250.2 | 2250.1 |
| `f32_sub` | hard | 206.3 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `f32_sub` | soft | 2575.5 | 2450.3 | 2450.2 | 2450.2 | 2450.3 | 2462.8 | 2450.4 | 2450.2 |
| `f32_mul` | hard | 200.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `f32_mul` | soft | 1081.4 | 975.1 | 975.1 | 875.1 | 825.1 | 875.1 | 875.1 | 725.1 |
| `f32_div` | hard | 275.0 | 175.0 | 175.0 | 175.0 | 175.0 | 175.0 | 175.0 | 175.0 |
| `f32_div` | soft | 1525.3 | 1450.2 | 1450.1 | 1500.1 | 1450.2 | 1450.2 | 1550.2 | 1400.1 |
| `f32_cmp` | hard | 306.3 | 175.0 | 175.0 | 175.0 | 175.0 | 200.0 | 200.0 | 112.5 |
| `f32_cmp` | soft | 437.5 | 325.0 | 337.5 | 325.0 | 325.0 | 337.5 | 337.5 | 337.5 |
| `f32_from_s32` | hard | 187.5 | 112.5 | 100.0 | 112.5 | 112.5 | 100.0 | 100.0 | 100.0 |
| `f32_from_s32` | soft | 675.2 | 600.0 | 600.0 | 450.0 | 600.0 | 425.0 | 475.1 | 450.0 |
| `f32_to_s32` | hard | 187.5 | 100.0 | 112.5 | 100.0 | 112.5 | 100.0 | 112.5 | 112.5 |
| `f32_to_s32` | soft | 462.5 | 375.0 | 375.0 | 375.0 | 375.0 | 375.0 | 387.5 | 375.0 |

Soft time divided by hard time, loop included in both:

| operation | -O0 | -O1 | -O2 | -O3 | -Os | -Og | -Oz | -Ofast |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `f32_add` | 11.6 | 21.5 | 21.5 | 22.5 | 21.5 | 21.6 | 22.5 | 22.5 |
| `f32_sub` | 12.5 | 24.5 | 24.5 | 24.5 | 24.5 | 24.6 | 24.5 | 24.5 |
| `f32_mul` | 5.4 | 9.8 | 9.8 | 8.8 | 8.3 | 8.8 | 8.8 | 7.3 |
| `f32_div` | 5.5 | 8.3 | 8.3 | 8.6 | 8.3 | 8.3 | 8.9 | 8.0 |
| `f32_cmp` | 1.4 | 1.9 | 1.9 | 1.9 | 1.9 | 1.7 | 1.7 | 3.0 |
| `f32_from_s32` | 3.6 | 5.3 | 6.0 | 4.0 | 5.3 | 4.3 | 4.8 | 4.5 |
| `f32_to_s32` | 2.5 | 3.8 | 3.3 | 3.8 | 3.3 | 3.8 | 3.4 | 3.3 |

Time of the operation alone: the line above less the `base_f32` line of the same implementation and level. The hard values are a few clock cycles, the same size as the level-to-level scatter of the `base_f32` lines themselves, so read them as "about one to two cycles" where they are near zero.

| operation | impl | -O0 | -O1 | -O2 | -O3 | -Os | -Og | -Oz | -Ofast |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `f32_add` | hard | 25.0 | 0.0 | 12.5 | 0.0 | 12.5 | 12.5 | 12.5 | 12.5 |
| `f32_add` | soft | 2131.5 | 2062.7 | 2050.1 | 2162.6 | 2050.2 | 2062.7 | 2162.7 | 2150.1 |
| `f32_sub` | hard | 31.2 | 0.0 | 12.5 | 0.0 | 12.5 | 12.5 | 12.5 | 12.5 |
| `f32_sub` | soft | 2394.3 | 2362.8 | 2350.2 | 2362.7 | 2350.3 | 2362.8 | 2362.9 | 2350.2 |
| `f32_mul` | hard | 25.0 | 0.0 | 12.5 | 0.0 | 12.5 | 12.5 | 12.5 | 12.5 |
| `f32_mul` | soft | 900.1 | 887.6 | 875.1 | 787.6 | 725.1 | 775.1 | 787.6 | 625.1 |
| `f32_div` | hard | 100.0 | 75.0 | 87.5 | 75.0 | 87.5 | 87.5 | 87.5 | 87.5 |
| `f32_div` | soft | 1344.0 | 1362.7 | 1350.1 | 1412.6 | 1350.2 | 1350.2 | 1462.7 | 1300.1 |
| `f32_cmp` | hard | 131.2 | 75.0 | 87.5 | 75.0 | 87.5 | 112.5 | 112.5 | 25.0 |
| `f32_cmp` | soft | 256.2 | 237.5 | 237.5 | 237.5 | 225.0 | 237.5 | 250.0 | 237.5 |
| `f32_from_s32` | hard | 12.5 | 12.5 | 12.5 | 12.5 | 25.0 | 12.5 | 12.5 | 12.5 |
| `f32_from_s32` | soft | 493.9 | 512.5 | 500.0 | 362.5 | 500.0 | 325.0 | 387.6 | 350.0 |
| `f32_to_s32` | hard | 12.5 | 0.0 | 25.0 | 0.0 | 25.0 | 12.5 | 25.0 | 25.0 |
| `f32_to_s32` | soft | 281.3 | 287.5 | 275.0 | 287.5 | 275.0 | 275.0 | 300.0 | 275.0 |

## All operations

Time per iteration, loop included.

| operation | impl | -O0 | -O1 | -O2 | -O3 | -Os | -Og | -Oz | -Ofast |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `base_u32` | native | 181.3 | 87.5 | 100.0 | 87.5 | 87.5 | 100.0 | 100.0 | 100.0 |
| `base_u64` | native | 262.5 | 175.0 | 175.0 | 175.0 | 162.5 | 175.0 | 175.0 | 175.0 |
| `base_f32` | hard | 175.0 | 100.0 | 87.5 | 100.0 | 87.5 | 87.5 | 87.5 | 87.5 |
| `base_f32` | soft | 181.3 | 87.5 | 100.0 | 87.5 | 100.0 | 100.0 | 87.5 | 100.0 |
| `base_f64` | soft | 237.5 | 175.0 | 175.0 | 175.0 | 175.0 | 187.5 | 175.0 | 175.0 |
| `u32_add` | native | 187.5 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `u32_mul` | native | 200.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `u32_div` | native | 250.0 | 150.0 | 150.0 | 150.0 | 150.0 | 150.0 | 150.0 | 150.0 |
| `s32_div` | native | 250.0 | 150.0 | 150.0 | 150.0 | 150.0 | 150.0 | 150.0 | 150.0 |
| `u32_shift` | native | 206.3 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `u64_add` | native | 287.5 | 200.0 | 175.0 | 200.0 | 200.0 | 200.0 | 200.0 | 175.0 |
| `u64_mul` | native | 325.0 | 225.0 | 200.0 | 225.0 | 200.0 | 250.0 | 200.0 | 200.0 |
| `u64_div` | soft | 11426.6 | 11100.8 | 11200.7 | 11150.7 | 11300.6 | 11275.8 | 11200.9 | 11200.7 |
| `f32_add` | hard | 200.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `f32_add` | soft | 2312.8 | 2150.2 | 2150.1 | 2250.1 | 2150.2 | 2162.7 | 2250.2 | 2250.1 |
| `f32_sub` | hard | 206.3 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `f32_sub` | soft | 2575.5 | 2450.3 | 2450.2 | 2450.2 | 2450.3 | 2462.8 | 2450.4 | 2450.2 |
| `f32_mul` | hard | 200.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 | 100.0 |
| `f32_mul` | soft | 1081.4 | 975.1 | 975.1 | 875.1 | 825.1 | 875.1 | 875.1 | 725.1 |
| `f32_div` | hard | 275.0 | 175.0 | 175.0 | 175.0 | 175.0 | 175.0 | 175.0 | 175.0 |
| `f32_div` | soft | 1525.3 | 1450.2 | 1450.1 | 1500.1 | 1450.2 | 1450.2 | 1550.2 | 1400.1 |
| `f32_cmp` | hard | 306.3 | 175.0 | 175.0 | 175.0 | 175.0 | 200.0 | 200.0 | 112.5 |
| `f32_cmp` | soft | 437.5 | 325.0 | 337.5 | 325.0 | 325.0 | 337.5 | 337.5 | 337.5 |
| `f32_from_s32` | hard | 187.5 | 112.5 | 100.0 | 112.5 | 112.5 | 100.0 | 100.0 | 100.0 |
| `f32_from_s32` | soft | 675.2 | 600.0 | 600.0 | 450.0 | 600.0 | 425.0 | 475.1 | 450.0 |
| `f32_to_s32` | hard | 187.5 | 100.0 | 112.5 | 100.0 | 112.5 | 100.0 | 112.5 | 112.5 |
| `f32_to_s32` | soft | 462.5 | 375.0 | 375.0 | 375.0 | 375.0 | 375.0 | 387.5 | 375.0 |
| `f64_add` | soft | 3500.7 | 3350.4 | 3262.7 | 3350.2 | 3350.3 | 3350.4 | 3312.9 | 3312.7 |
| `f64_mul` | soft | 2050.4 | 1925.2 | 1725.2 | 1925.1 | 1925.2 | 1850.2 | 1875.2 | 1875.1 |
| `f64_div` | soft | 3300.7 | 3175.4 | 3075.3 | 3175.3 | 3175.4 | 3150.5 | 3125.5 | 3125.3 |

## What the numbers show

- With the embedded floating-point instructions, an add, subtract, multiply or conversion costs about as much as a 32 bit integer add (100 ns per iteration from `-O1` up); a divide costs as much as an integer divide (175 ns against 150 ns).
- The library calls are far slower: at `-O2` 21.5 times for add, 24.5 for subtract, 9.8 for multiply, 8.3 for divide, 6.0 for conversion from `int32_t`, 3.3 for conversion to `int32_t` and 1.9 for a compare (loop included on both sides).
- Double precision has no instructions on this core. `f64_add` and `f64_div` take about 3.1 to 3.5 µs and `f64_mul` 1.7 to 2.1 µs at every level.
- `u64_div`, a library call, is the slowest operation: about 11.2 µs.
- From `-O1` up the optimisation level changes little, because each loop is a few instructions and the soft time is spent in the library, which is the same prebuilt compiler-rt in every image. `-O0` adds about 90 to 100 ns of loop overhead to every line.
- The soft lines still differ between levels by up to 250 ns (`f32_mul`: 725 to 975 ns from `-O1` up) although the library code is identical. The likely cause is where the linker places that code in each image; this was not investigated.
- `-Ofast` is the one level that changes a hard line clearly: `f32_cmp` takes 112.5 ns against 175 ns. That fits fast-math dropping the NaN test that description.txt describes; the generated code was not inspected.
- The checksum of every line is the same at all eight levels, `-Ofast` included, and hard and soft agree for every operation.

## Image size

| level | text | data | bss |
|---|---:|---:|---:|
| `-O0` | 11331 | 536 | 4252 |
| `-O1` | 9261 | 880 | 4252 |
| `-O2` | 9258 | 880 | 4252 |
| `-O3` | 9338 | 880 | 4252 |
| `-Os` | 8989 | 880 | 4252 |
| `-Og` | 9869 | 880 | 4252 |
| `-Oz` | 9085 | 880 | 4252 |
| `-Ofast` | 9306 | 884 | 4252 |

Bytes, from `llvm-size`.

## How the results were taken

The serial port of the OpenSDA interface was not available on the test machine (no driver bound to it), so the output was read through the debugger:

1. `opensda-server -startserver -device=MPC5744P -interface=OPENSDA -port=USB1` (the P&E GDB server, port 7224).
2. `opensda flash --verify -s localhost:7224 Benchmark_MPC5744P.hex` programs the image through that server.
3. A GDB remote protocol client resets the target, sets a hardware breakpoint on `uart_putc` and continues. At each stop it reads r3, the character about to be sent, and continues again until the line `run 1 complete`.

The core halts only inside `uart_putc`. The timer is read immediately before and after each kernel call, and no output is written between those two reads, so the halts are outside every timed interval.

`-Og`, `-Oz` and `-Ofast` are not in the Makefile's list of levels but build with `make OPT=g`, `OPT=z` and `OPT=fast`. clang reports `-Ofast` as deprecated; the build has no other warning at any level.

## Raw output

### -O0

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=O0 target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native    5516881    1000004    181262  0xB2D05E07
base_u64      native    3809180    1000001    262523  0x88888888
base_f32      hard      5713164    1000006    175035  0x40490FDB
base_f32      soft      5713164    1035711    181285  0x40490FDB
base_f64      soft      4209748    1000002    237544  0x144D0CE3
u32_add       native    5332996    1000000    187511  0xB2D0FC3E
u32_mul       native    4999723    1000004    200011  0x04CC8581
u32_div       native    3999823    1000000    250011  0x00012154
s32_div       native    3999829    1000003    250011  0xFFFEFBAE
u32_shift     native    4848224    1000003    206261  0x03800000
u64_add       native    3477974    1000001    287524  0x8BEC5631
u64_mul       native    3076453     999999    325049  0x12D91527
u64_div       soft        87514     999991  11426644  0x00000078
f32_add       hard      4999122    1000001    200035  0x40BB8418
f32_add       soft      4999122   11561905   2312787  0x40BB8418
f32_sub       hard      4847668     999999    206284  0x3ED8BC38
f32_sub       soft      4847668   12485409   2575549  0x3ED8BC38
f32_mul       hard      4999122    1000001    200035  0x4108A2C0
f32_mul       soft      4999122    5406080   1081406  0x4108A2C0
f32_div       hard      3635909    1000000    275034  0x3F93EEE0
f32_div       soft      3635909    5545904   1525314  0x3F93EEE0
f32_cmp       hard      3265053    1000005    306275  0x00000000
f32_cmp       soft      3265053    1428578    437535  0x00000000
f32_from_s32  hard      5332346    1000001    187534  0xCEEE6B28
f32_from_s32  soft      5332346    3600156    675154  0xCEEE6B28
f32_to_s32    hard      5332986    1000002    187512  0x00000003
f32_to_s32    soft      5332986    2466717    462539  0x00000003
f64_add       soft       285658     999999   3500686  0xAFBB32C2
f64_mul       soft       487717     999999   2050369  0x4B64C02C
f64_div       soft       302964     999999   3300720  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

### -O1

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=O1 target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native   11428222    1000002     87502  0xB2D05E07
base_u64      native    5714024     999998    175007  0x88888888
base_f32      hard     11427799    1142848    100005  0x40490FDB
base_f32      soft     11427799    1000003     87506  0x40490FDB
base_f64      soft      5713662    1000007    175020  0x144D0CE3
u32_add       native    9999713    1000002    100003  0xB2D0FC3E
u32_mul       native    9999599     999998    100003  0x04CC8581
u32_div       native    6666488     999998    150003  0x00012154
s32_div       native    6666539    1000001    150003  0xFFFEFBAE
u32_shift     native    9999618     999998    100003  0x03800000
u64_add       native    4999799     999998    200007  0x8BEC5631
u64_mul       native    4444293     999998    225007  0x12D91527
u64_div       soft        90083     999994  11100810  0x00000078
f32_add       hard      9999389    1000002    100006  0x40BB8418
f32_add       soft      9999389   21500273   2150158  0x40BB8418
f32_sub       hard      9999370     999998    100006  0x3ED8BC38
f32_sub       soft      9999370   24501264   2450280  0x3ED8BC38
f32_mul       hard      9999275     999998    100007  0x4108A2C0
f32_mul       soft      9999275    9750270    975097  0x4108A2C0
f32_div       hard      5713912    1000003    175011  0x3F93EEE0
f32_div       soft      5713912    8286254   1450189  0x3F93EEE0
f32_cmp       hard      5714024     999998    175007  0x00000000
f32_cmp       soft      5714024    1857180    325021  0x00000000
f32_from_s32  hard      8888482    1000002    112505  0xCEEE6B28
f32_from_s32  soft      8888482    5333456    600041  0xCEEE6B28
f32_to_s32    hard      9999599     999998    100003  0x00000003
f32_to_s32    soft      9999599    3750110    375026  0x00000003
f64_add       soft       298475    1000006   3350385  0xAFBB32C2
f64_mul       soft       519424    1000004   1925218  0x4B64C02C
f64_div       soft       314919    1000004   3175434  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

### -O2

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=O2 target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native    9999732    1000004    100003  0xB2D05E07
base_u64      native    5714049    1000004    175008  0x88888888
base_f32      hard     11428098    1000004     87504  0x40490FDB
base_f32      soft     11428098    1142847    100003  0x40490FDB
base_f64      soft      5713986    1000013    175011  0x144D0CE3
u32_add       native    9999656    1000004    100003  0xB2D0FC3E
u32_mul       native    9999732    1000004    100003  0x04CC8581
u32_div       native    6666514    1000002    150003  0x00012154
s32_div       native    6666547    1000002    150003  0xFFFEFBAE
u32_shift     native    9999637    1000004    100004  0x03800000
u64_add       native    5714036    1000004    175008  0x8BEC5631
u64_mul       native    4999799    1000004    200008  0x12D91527
u64_div       soft        89280     999997  11200693  0x00000078
f32_add       hard      9999694    1000004    100003  0x40BB8418
f32_add       soft      9999694   21500441   2150109  0x40BB8418
f32_sub       hard      9999618    1000004    100004  0x3ED8BC38
f32_sub       soft      9999618   24501017   2450195  0x3ED8BC38
f32_mul       hard      9999618    1000004    100004  0x4108A2C0
f32_mul       soft      9999618    9750299    975067  0x4108A2C0
f32_div       hard      5714036    1000004    175008  0x3F93EEE0
f32_div       soft      5714036    8286154   1450140  0x3F93EEE0
f32_cmp       hard      5714049    1000004    175008  0x00000000
f32_cmp       soft      5714049    1928609    337520  0x00000000
f32_from_s32  hard      9999637    1000004    100004  0xCEEE6B28
f32_from_s32  soft      9999637    6000057    600027  0xCEEE6B28
f32_to_s32    hard      8888632    1000003    112503  0x00000003
f32_to_s32    soft      8888632    3333441    375023  0x00000003
f64_add       soft       306493    1000004   3262732  0xAFBB32C2
f64_mul       soft       579659    1000002   1725156  0x4B64C02C
f64_div       soft       325174    1000004   3075289  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

### -O3

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=O3 target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native   11428048     999985     87502  0xB2D05E07
base_u64      native    5714086     999998    175005  0x88888888
base_f32      hard     11428023    1142848    100004  0x40490FDB
base_f32      soft     11428023    1000000     87504  0x40490FDB
base_f64      soft      5713949    1000005    175011  0x144D0CE3
u32_add       native    9999580     999985    100002  0xB2D0FC3E
u32_mul       native    9999580     999987    100002  0x04CC8581
u32_div       native    6666539     999998    150002  0x00012154
s32_div       native    6666488     999991    150002  0xFFFEFBAE
u32_shift     native    9999713     999998    100002  0x03800000
u64_add       native    4999790     999987    200005  0x8BEC5631
u64_mul       native    4444293     999989    225005  0x12D91527
u64_div       soft        89680     999991  11150664  0x00000078
f32_add       hard      9999561     999987    100003  0x40BB8418
f32_add       soft      9999561   22499928   2250091  0x40BB8418
f32_sub       hard      9999675    1000010    100004  0x3ED8BC38
f32_sub       soft      9999675   24501035   2450183  0x3ED8BC38
f32_mul       hard      9999561     999987    100003  0x4108A2C0
f32_mul       soft      9999561    8750303    875068  0x4108A2C0
f32_div       hard      5714086    1000009    175007  0x3F93EEE0
f32_div       soft      5714086    8571844   1500125  0x3F93EEE0
f32_cmp       hard      5714011     999985    175005  0x00000000
f32_cmp       soft      5714011    1857167    325019  0x00000000
f32_from_s32  hard      8888647    1000008    112504  0xCEEE6B28
f32_from_s32  soft      8888647    4000163    450030  0xCEEE6B28
f32_to_s32    hard      9999599     999987    100002  0x00000003
f32_to_s32    soft      9999599    3750102    375025  0x00000003
f64_add       soft       298490     999998   3350189  0xAFBB32C2
f64_mul       soft       519444     999998   1925132  0x4B64C02C
f64_div       soft       314936    1000004   3175262  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

### -Os

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=Os target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native   11428197    1000000     87502  0xB2D05E07
base_u64      native    6153571    1000000    162507  0x88888888
base_f32      hard     11427624    1000005     87507  0x40490FDB
base_f32      soft     11427624    1142830    100005  0x40490FDB
base_f64      soft      5713588     999979    175017  0x144D0CE3
u32_add       native    9999713    1000000    100002  0xB2D0FC3E
u32_mul       native    9999675    1000000    100003  0x04CC8581
u32_div       native    6666522    1000000    150003  0x00012154
s32_div       native    6666539    1000000    150002  0xFFFEFBAE
u32_shift     native    9999675    1000000    100003  0x03800000
u64_add       native    4999828    1000000    200006  0x8BEC5631
u64_mul       native    4999828    1000000    200006  0x12D91527
u64_div       soft        88491     999998  11300567  0x00000078
f32_add       hard      9999332     999993    100006  0x40BB8418
f32_add       soft      9999332   21500212   2150164  0x40BB8418
f32_sub       hard      9999351    1000012    100007  0x3ED8BC38
f32_sub       soft      9999351   24501279   2450286  0x3ED8BC38
f32_mul       hard      9999351    1000006    100007  0x4108A2C0
f32_mul       soft      9999351    8250472    825100  0x4108A2C0
f32_div       hard      5713799     999992    175013  0x3F93EEE0
f32_div       soft      5713799    8286107   1450192  0x3F93EEE0
f32_cmp       hard      5714061    1000000    175006  0x00000000
f32_cmp       soft      5714061    1857183    325019  0x00000000
f32_from_s32  hard      8888391    1000000    112506  0xCEEE6B28
f32_from_s32  soft      8888391    5333334    600033  0xCEEE6B28
f32_to_s32    hard      8888647    1000000    112503  0x00000003
f32_to_s32    soft      8888647    3333453    375023  0x00000003
f64_add       soft       298476     999995   3350336  0xAFBB32C2
f64_mul       soft       519425    1000000   1925206  0x4B64C02C
f64_div       soft       314921     999999   3175397  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

### -Og

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=Og target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native    9999694    1000002    100003  0xB2D05E07
base_u64      native    5713986     999998    175008  0x88888888
base_f32      hard     11427624     999998     87507  0x40490FDB
base_f32      soft     11427624    1142839    100006  0x40490FDB
base_f64      soft      5332747     999994    187519  0x144D0CE3
u32_add       native    9999561     999998    100004  0xB2D0FC3E
u32_mul       native    9999542     999998    100004  0x04CC8581
u32_div       native    6666514    1000001    150003  0x00012154
s32_div       native    6666463     999998    150004  0xFFFEFBAE
u32_shift     native    9999656    1000002    100003  0x03800000
u64_add       native    4999771     999998    200008  0x8BEC5631
u64_mul       native    3999853     999999    250008  0x12D91527
u64_div       soft        88685     999993  11275787  0x00000078
f32_add       hard      9999256    1000002    100007  0x40BB8418
f32_add       soft      9999256   21625131   2162674  0x40BB8418
f32_sub       hard      9999275     999999    100007  0x3ED8BC38
f32_sub       soft      9999275   24626450   2462823  0x3ED8BC38
f32_mul       hard      9999256    1000002    100007  0x4108A2C0
f32_mul       soft      9999256    8750372    875102  0x4108A2C0
f32_div       hard      5713812     999998    175014  0x3F93EEE0
f32_div       soft      5713812    8286161   1450198  0x3F93EEE0
f32_cmp       hard      4999780     999998    200008  0x00000000
f32_cmp       soft      4999780    1687559    337526  0x00000000
f32_from_s32  hard      9999370     999995    100005  0xCEEE6B28
f32_from_s32  soft      9999370    4250229    425049  0xCEEE6B28
f32_to_s32    hard      9999542     999998    100004  0x00000003
f32_to_s32    soft      9999542    3750111    375028  0x00000003
f64_add       soft       298472     999998   3350391  0xAFBB32C2
f64_mul       soft       540469     999998   1850241  0x4B64C02C
f64_div       soft       317413     999997   3150460  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

### -Oz

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=Oz target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native    9999675    1000000    100003  0xB2D05E07
base_u64      native    5714011     999998    175008  0x88888888
base_f32      hard     11427425     999992     87508  0x40490FDB
base_f32      soft     11427425     999996     87508  0x40490FDB
base_f64      soft      5713575     999992    175020  0x144D0CE3
u32_add       native    9999675     999996    100002  0xB2D0FC3E
u32_mul       native    9999618    1000000    100003  0x04CC8581
u32_div       native    6666505     999997    150003  0x00012154
s32_div       native    6666522     999997    150002  0xFFFEFBAE
u32_shift     native    9999599     999996    100003  0x03800000
u64_add       native    4999780     999996    200008  0x8BEC5631
u64_mul       native    4999780     999996    200008  0x12D91527
u64_div       soft        89277     999985  11200925  0x00000078
f32_add       hard      9999046     999989    100008  0x40BB8418
f32_add       soft      9999046   22499837   2250198  0x40BB8418
f32_sub       hard      9999027     999993    100009  0x3ED8BC38
f32_sub       soft      9999027   24501706   2450409  0x3ED8BC38
f32_mul       hard      9999122     999989    100007  0x4108A2C0
f32_mul       soft      9999122    8750423    875119  0x4108A2C0
f32_div       hard      5713675    1000001    175018  0x3F93EEE0
f32_div       soft      5713675    8857452   1550219  0x3F93EEE0
f32_cmp       hard      4999790     999996    200007  0x00000000
f32_cmp       soft      4999790    1687555    337525  0x00000000
f32_from_s32  hard      9999160    1000000    100008  0xCEEE6B28
f32_from_s32  soft      9999160    4750190    475058  0xCEEE6B28
f32_to_s32    hard      8888617     999996    112503  0x00000003
f32_to_s32    soft      8888617    3444617    387531  0x00000003
f64_add       soft       301845     999994   3312941  0xAFBB32C2
f64_mul       soft       533262     999998   1875247  0x4B64C02C
f64_div       soft       319950     999997   3125481  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

### -Ofast

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=Ofast target_ms=1000
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native    9999599     999988    100002  0xB2D05E07
base_u64      native    5714011     999987    175006  0x88888888
base_f32      hard     11427998    1000000     87504  0x40490FDB
base_f32      soft     11427998    1142835    100003  0x40490FDB
base_f64      soft      5714024    1000022    175011  0x144D0CE3
u32_add       native    9999618     999990    100002  0xB2D0FC3E
u32_mul       native    9999599     999988    100002  0x04CC8581
u32_div       native    6666539    1000000    150002  0x00012154
s32_div       native    6666488     999992    150002  0xFFFEFBAE
u32_shift     native    9999694    1000000    100003  0x03800000
u64_add       native    5713999     999987    175006  0x8BEC5631
u64_mul       native    4999780     999990    200006  0x12D91527
u64_div       soft        89279     999988  11200717  0x00000078
f32_add       hard      9999561     999989    100003  0x40BB8418
f32_add       soft      9999561   22499928   2250091  0x40BB8418
f32_sub       hard      9999675    1000011    100004  0x3ED8BC38
f32_sub       soft      9999675   24500974   2450177  0x3ED8BC38
f32_mul       hard      9999561     999989    100003  0x4108A2C0
f32_mul       soft      9999561    7250460    725077  0x4108A2C0
f32_div       hard      5714073    1000011    175008  0x3F93EEE0
f32_div       soft      5714073    8000504   1400140  0x3F93EEE0
f32_cmp       hard      8888542     999991    112503  0x00000000
f32_cmp       soft      8888542    3000080    337522  0x00000000
f32_from_s32  hard      9999580     999989    100003  0xCEEE6B28
f32_from_s32  soft      9999580    4500109    450029  0xCEEE6B28
f32_to_s32    hard      8888677    1000000    112502  0x00000003
f32_to_s32    soft      8888677    3333478    375025  0x00000003
f64_add       soft       301868     999997   3312696  0xAFBB32C2
f64_mul       soft       533294    1000000   1875139  0x4B64C02C
f64_div       soft       319974    1000007   3125277  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

## QEMU

The same LLVM `-O2` image, rebuilt with `TARGET_MS=20`, run in `qemu-system-ppc -M devkit-mpc5744p,ext-12v=on`. LINFlexD_1 is `serial1` on this machine (the SBC LIN transceiver, powered only with 12 V). Times below are run 1. They are not the board times above: the guest PIT is either the host clock or an instruction count, not the 6.25 ns cycle of the MPC5744P.

Date 2026-12-09. Toolchain as in the board section. QEMU is the e200 fork's `qemu-system-ppc`.

### realtime

No `-icount`. The PIT follows the host clock. The process was stopped at 10.00 s of wall time. Run 1's timed loops are 2.186 s of PIT time. Three full passes finished in the window (6.539 s of PIT time inside the timed loops); run 4 was cut off after `u64_div`.

The host executes these loops faster than a 160 MHz e200, so integer and hard-float lines fall below one 6.25 ns cycle. `f32_add` hard is 4.3 ns here and 100.0 ns on the board.

| operation | impl | ns/op |
|---|---|---:|
| `base_u32` | native | 3.0 |
| `base_u64` | native | 4.1 |
| `base_f32` | hard | 3.8 |
| `base_f32` | soft | 3.7 |
| `base_f64` | soft | 4.7 |
| `u32_add` | native | 2.9 |
| `u32_mul` | native | 3.1 |
| `u32_div` | native | 3.1 |
| `s32_div` | native | 3.4 |
| `u32_shift` | native | 3.0 |
| `u64_add` | native | 4.6 |
| `u64_mul` | native | 4.8 |
| `u64_div` | soft | 187.3 |
| `f32_add` | hard | 4.3 |
| `f32_add` | soft | 98.3 |
| `f32_sub` | hard | 4.6 |
| `f32_sub` | soft | 99.7 |
| `f32_mul` | hard | 4.4 |
| `f32_mul` | soft | 62.2 |
| `f32_div` | hard | 4.4 |
| `f32_div` | soft | 69.0 |
| `f32_cmp` | hard | 6.1 |
| `f32_cmp` | soft | 26.1 |
| `f32_from_s32` | hard | 4.3 |
| `f32_from_s32` | soft | 23.0 |
| `f32_to_s32` | hard | 15.9 |
| `f32_to_s32` | soft | 24.9 |
| `f64_add` | soft | 119.0 |
| `f64_mul` | soft | 72.0 |
| `f64_div` | soft | 100.2 |

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=O2 target_ms=20
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native    6861398      20341      2964  0xB2D05E07
base_u64      native    4842992      19897      4108  0x88888888
base_f32      hard      5436478      20397      3751  0x40490FDB
base_f32      soft      5436478      20146      3705  0x40490FDB
base_f64      soft      4172954      19629      4703  0x144D0CE3
u32_add       native    6837921      19965      2919  0xB2D0FC3E
u32_mul       native    6944599      21727      3128  0x04CC8581
u32_div       native    6518258      19938      3058  0x00012154
s32_div       native    5874632      20264      3449  0xFFFEFBAE
u32_shift     native    6842550      20213      2954  0x03800000
u64_add       native    4141775      19196      4634  0x8BEC5631
u64_mul       native    4103774      19710      4803  0x12D91527
u64_div       soft       107109      20065    187333  0x00000078
f32_add       hard      4704211      20053      4262  0x40BB8418
f32_add       soft      4704211     462336     98281  0x40BB8418
f32_sub       hard      4414539      20398      4620  0x3ED8BC38
f32_sub       soft      4414539     440120     99697  0x3ED8BC38
f32_mul       hard      4645407      20217      4352  0x4108A2C0
f32_mul       soft      4645407     288813     62171  0x4108A2C0
f32_div       hard      4425427      19317      4365  0x3F93EEE0
f32_div       soft      4425427     305179     68960  0x3F93EEE0
f32_cmp       hard      3317432      20091      6056  0x00000000
f32_cmp       soft      3317432      86567     26094  0x00000000
f32_from_s32  hard      4807969      20622      4289  0xCEEE6B28
f32_from_s32  soft      4807969     110582     22999  0xCEEE6B28
f32_to_s32    hard      1272862      20192     15864  0x00000003
f32_to_s32    soft      1272862      31735     24932  0x00000003
f64_add       soft       156926      18667    118955  0xAFBB32C2
f64_mul       soft       265828      19130     71963  0x4B64C02C
f64_div       soft       199604      19997    100185  0xC9D56065
Benchmark_MPC5744P run 1 complete
```

### host clock

`-icount shift=4,sleep=off`: 16 ns of virtual time per instruction, and no sleep to stay with wall time. The process ran 90.00 s of wall time and finished 348 passes. Timed loops in those passes are 741.08 s of guest PIT time, so the guest clock ran at 8.23 times wall time. That is 4.63×10^10 instructions in the timed loops, 515 MIPS on this host. The model's instruction clock is 62.5 MHz (one instruction per 16 ns tick).

Nanoseconds per iteration are multiples of that 16 ns tick. `f32_add` hard is 80 ns (5 instructions) against 100.0 ns on the board; soft `f32_add` is 1680 ns (105 instructions) against 2150 ns on the board.

| operation | impl | ns/op | instructions |
|---|---|---:|---:|
| `base_u32` | native | 64.0 | 4 |
| `base_u64` | native | 208.0 | 13 |
| `base_f32` | hard | 64.0 | 4 |
| `base_f32` | soft | 64.0 | 4 |
| `base_f64` | soft | 208.0 | 13 |
| `u32_add` | native | 80.0 | 5 |
| `u32_mul` | native | 80.0 | 5 |
| `u32_div` | native | 80.0 | 5 |
| `s32_div` | native | 80.0 | 5 |
| `u32_shift` | native | 96.0 | 6 |
| `u64_add` | native | 240.0 | 15 |
| `u64_mul` | native | 304.0 | 19 |
| `u64_div` | soft | 13712.6 | 857 |
| `f32_add` | hard | 80.0 | 5 |
| `f32_add` | soft | 1680.1 | 105 |
| `f32_sub` | hard | 80.0 | 5 |
| `f32_sub` | soft | 1728.1 | 108 |
| `f32_mul` | hard | 80.0 | 5 |
| `f32_mul` | soft | 832.0 | 52 |
| `f32_div` | hard | 80.0 | 5 |
| `f32_div` | soft | 1248.1 | 78 |
| `f32_cmp` | hard | 208.0 | 13 |
| `f32_cmp` | soft | 432.0 | 27 |
| `f32_from_s32` | hard | 80.0 | 5 |
| `f32_from_s32` | soft | 592.0 | 37 |
| `f32_to_s32` | hard | 80.0 | 5 |
| `f32_to_s32` | soft | 432.0 | 27 |
| `f64_add` | soft | 2528.2 | 158 |
| `f64_mul` | soft | 1520.1 | 95 |
| `f64_div` | soft | 2752.2 | 172 |

```
Benchmark_MPC5744P run 1: toolchain=llvm opt=O2 target_ms=20
operation     impl   iterations    time_us  ps_per_op  checksum
base_u32      native     312494      20000     64001  0xB2D05E07
base_u64      native      96151      20000    208006  0x88888888
base_f32      hard       312494      20000     64002  0x40490FDB
base_f32      soft       312494      20000     64001  0x40490FDB
base_f64      soft        96150      20000    208010  0x144D0CE3
u32_add       native     249993      20000     80002  0xB2D0FC3E
u32_mul       native     249993      20000     80002  0x04CC8581
u32_div       native     249993      20000     80002  0x00012154
s32_div       native     249993      20000     80002  0xFFFEFBAE
u32_shift     native     208328      20000     96002  0x03800000
u64_add       native      83331      20000    240007  0x8BEC5631
u64_mul       native      65788      20000    304009  0x12D91527
u64_div       soft         1458      19992  13712585  0x00000078
f32_add       hard       249993      20000     80002  0x40BB8418
f32_add       soft       249993     420005   1680067  0x40BB8418
f32_sub       hard       249993      20000     80002  0x3ED8BC38
f32_sub       soft       249993     432004   1728067  0x3ED8BC38
f32_mul       hard       249992      20000     80002  0x4108A2C0
f32_mul       soft       249992     208002    832034  0x4108A2C0
f32_div       hard       249992      20000     80002  0x3F93EEE0
f32_div       soft       249992     312006   1248067  0x3F93EEE0
f32_cmp       hard        96151      20000    208006  0x00000000
f32_cmp       soft        96151      41538    432016  0x00000000
f32_from_s32  hard       249992      20000     80002  0xCEEE6B28
f32_from_s32  soft       249992     147999    592017  0xCEEE6B28
f32_to_s32    hard       249993      20000     80002  0x00000003
f32_to_s32    soft       249993     108001    432016  0x00000003
f64_add       soft         7910      19997   2528154  0xAFBB32C2
f64_mul       soft        13157      19999   1520095  0x4B64C02C
f64_div       soft         7267      20000   2752174  0xC9D56065
Benchmark_MPC5744P run 1 complete
```
