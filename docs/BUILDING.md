# MPC5744P examples: building with GCC and with clang

Every project in this directory builds for the DEVKIT-MPC5744P board
(e200z4251n3 core, VLE code) with either toolchain:

- **GCC**: NXP's `powerpc-eabivle` GCC 4.9 from S32 Design Studio (the default)
- **clang**: clang, ld.lld and compiler-rt from an LLVM build with e200 and VLE
  support (`TOOLCHAIN=llvm`), with no GCC component

Both use NXP's EWL C library, the board's `startup.S` and the linker scripts in
`MPC5744P/`. Each project builds with `make` or with CMake, and the commands are
the same for every project.

## Toolchains

| Variable | Used by | Points at |
| --- | --- | --- |
| `VLE_TOOLCHAIN_DIR` | GCC | `powerpc-eabivle-4_9` (holds `bin/powerpc-eabivle-gcc`) |
| `VLE_EWL_DIR` | both | `e200_ewl2` (EWL headers and `lib/e200z4/fp/*.a`) |
| `LLVM_TOOLCHAIN_DIR` | clang | LLVM build directory (holds `bin/clang`, `bin/ld.lld`, `bin/llvm-objcopy`) |

The Makefiles look for GCC and the EWL in the usual install places (see
[Cross-Compilation Toolchain](../../README.md#cross-compilation-toolchain)), so
`VLE_TOOLCHAIN_DIR` and `VLE_EWL_DIR` are only needed elsewhere. Without
`LLVM_TOOLCHAIN_DIR`, the `clang` in `PATH` is used.

Stock clang releases have no e200 or VLE support. One way to build the clang
toolchain, from the `ppc-e200-vle-claude` branch of
[llvm-project](https://github.com/dapperfu/llvm-project/tree/ppc-e200-vle-claude):

```bash
cmake -S llvm -B build-e200 -G Ninja -DCMAKE_BUILD_TYPE=Release -DLLVM_ENABLE_ASSERTIONS=ON -DLLVM_ENABLE_PROJECTS="clang;lld" -DLLVM_TARGETS_TO_BUILD="PowerPC;X86"
```

```bash
ninja -C build-e200
```

```bash
plans/tools/build_e200_runtimes.sh build-e200
```

The last step builds the compiler-rt builtins (in place of libgcc) for the
e200 cores. `LLVM_TOOLCHAIN_DIR` is then that `build-e200` directory. The
Makefile and CMake builds check that clang accepts `-mcpu=e200z4251n3 -mvle`
and that the builtins exist, and stop with an error otherwise. clang builds for
the board's e200z4251n3 core (VLE only, no SPE, core MPU); NXP GCC has no
`-mcpu` for it and uses `-mcpu=e200z4`, as do the EWL libraries
(`lib/e200z4/fp`).

## Building one project

From the project's directory, for example `Examples/MPC5744P/Hello_World`:

| | GCC | clang |
| --- | --- | --- |
| make | `make` | `TOOLCHAIN=llvm make` |
| CMake | `cmake -B build-gcc`, then `cmake --build build-gcc` | `cmake -B build-llvm -DTOOLCHAIN=llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm`, then `cmake --build build-llvm` |

`make -j8` works inside a project, as does `cmake --build build-gcc -j8`.

With CMake, give `TOOLCHAIN` and `LLVM_TOOLCHAIN_DIR` as `-D` options when
configuring. CMake keeps them in the build directory, and the build keeps its
toolchain when CMake re-runs the configure step during `cmake --build`. As
environment variables they are not kept: `TOOLCHAIN=llvm cmake -B build-llvm`
builds once, then fails when a CMake file changes unless `TOOLCHAIN` and
`LLVM_TOOLCHAIN_DIR` are still set. CMake fixes the compiler on the first
configure, so give each toolchain its own build directory, or reconfigure with
`cmake --fresh`. See
[Building with CMake](../../README.md#building-with-cmake).

The build writes these files to the project directory:

| File | What it is |
| --- | --- |
| `<Project>.elf` | the linked program; `make flash` programs this |
| `<Project>.hex`, `.s19`, `.bin` | Intel HEX, S-record and raw binary, made from the ELF by `objcopy` (`llvm-objcopy` for clang) |
| `<Project>.map` | the linker map (in the build directory with CMake) |

Things to know:

- **Switching toolchains**: run `make clean` first. Objects built by one
  toolchain are not rebuilt by the other. Each project compiles its own copy
  of the board's startup code (`<Project>/startup.o`), so building one
  project never reuses an object another project built with the other
  toolchain.
- **One toolchain's outputs at a time**: both toolchains, and both CMake build
  directories, write `<Project>.elf/.hex/.s19/.bin` to the same place, so the
  last build wins. To keep a GCC and a clang build side by side, build them in
  two checkouts (for example `git worktree add ../DEVKIT-llvm`), or use the
  board check below.
- **RAM builds**: `RAM=1 make` (or `-DRAM=1` when configuring CMake) links
  with `57xx_ram.ld` for running from SRAM under a debugger, with either
  toolchain. With CMake any `RAM` value selects RAM, `-DRAM=0` included;
  `cmake -B <dir> -URAM` returns to flash.
- **Flashing**: `make flash` programs the ELF with
  [opensda_flasher](https://github.com/dapperfu/opensda_flasher) (`osf flash`).

## Building every project

From this directory:

| GCC | clang |
| --- | --- |
| `make` | `TOOLCHAIN=llvm make` |

and `make clean` (with the same `TOOLCHAIN`) removes the outputs of all of
them. `make -j8` builds several projects at once. This Makefile keeps going
when a project fails, so check that every project has its `.elf`.

## The projects

All of them configure clocks and pins through SIUL2, MC_ME, MC_CGM and PLLDIG,
and service the INTC and the SWT watchdog; "Also uses" lists the other
peripherals each one programs.

| Project | What it does | Also uses | Notes |
| --- | --- | --- | --- |
| `Hello_World` | Puts the 16 MHz IRCOSC divided by 10 (1.6 MHz) on CLKOUT, which drives an LED; the red LED shows the program runs | | |
| `Hello_World_PLL` | Runs the PLL at 160 MHz and puts PLL/10 (16 MHz) on CLKOUT | | |
| `Hello_World_PLL_Interrupt` | PLL at 160 MHz, three PIT channels with different periods and a software interrupt, each toggling an LED | PIT | |
| `ADC_MPC5744P` | Scans ADC1_AN6 continuously and drives the RGB LED from the result | ADC | |
| `Benchmark_MPC5744P` | Times integer, `float` and `double` operations and prints one line per benchmark on the UART: `float` with the core's instructions and with library calls, built with GCC or LLVM to compare the two on the board | PIT, LINFlexD | `make toolchains` builds `toolchains/gcc.elf` and `toolchains/llvm.elf`. No interrupts. See its `description.txt` |
| `Buttons_Pot_CAN_MPC5744P` | SW1 toggles the blue LED, SW2 the red LED, and the potentiometer dims the green LED; buttons, potentiometer and LEDs go out in CAN message 0x120 every 10 ms, and an XCP server on CAN reads them | ADC, PIT, FlexCAN | `Buttons_Pot_CAN_MPC5744P.dbc` describes the message, `make a2l` (CMake: `--target a2l`) writes the A2L file. Needs another node on the bus. See its `description.txt` |
| `eDMA_MPC5744P` | Copies "Hello World" from one buffer to another with eDMA | eDMA, AIPS, SMPU, LINFlexD | Watch `TCD0_SourceData` and `TCD0_Destination` in the debugger |
| `eTimer_MPC5744P` | PLL1 at the maximum frequency and PLL0 at 50 MHz; an eTimer interrupt blinks an LED | eTimer | |
| `eTimer_Freq_Measurement_MPC5744P` | Measures an input signal's period with eTimer capture 1 and 2 | eTimer, PIT, LINFlexD | Prints over the UART |
| `FCCU_MPC5744P` | SW1 injects a fault: the MCU goes to SAFE mode and flashes the red LED; SW2 clears it | FCCU | |
| `FLASH_ECC_Error_Injection_MPC5744P` | Over-programs flash to cause a single-bit or multi-bit ECC error | C55FMC, MEMU, FCCU, LINFlexD | Pick the error type in the option at the end of `main` |
| `FlexCAN_MPC5744P` | Sends the CAN message "Hello" | FlexCAN, LINFlexD | `DEVKIT` and `LOOPBACK` in `include/can.h` pick the board and loopback mode |
| `FreeRTOS_XCP_MPC5744P` | FreeRTOS tasks: an 8 bit counter every second on the UART and CAN 0x100, the ADC value and LED colour on CAN 0x101, and an XCP server on CAN to read them | PIT, INTC, FlexCAN, LINFlexD, ADC | `make a2l` (CMake: `--target a2l`) writes the A2L file. See its `description.txt` |
| `LINFlexD_UART_MPC5744P` | Sends a string to a PC terminal over LINFlexD_1 and the USB port | LINFlexD | |
| `LINFlexD_LIN_Master_MPC5744P` | LIN master: sends "Hello", then asks the slave for "World" | LINFlexD | Needs a second board running the slave |
| `LINFlexD_LIN_Slave_MPC5744P` | LIN slave: receives "Hello" and answers "World" | LINFlexD | Needs a second board running the master |
| `LP_STOP_MPC5744P` | Enters STOP0 mode; a PIT interrupt after 1 s wakes it and toggles the blue LED | PIT, WKPU | Gets stuck under the P&E debugger: flash it, disconnect, and reset the board |
| `SGEN_FlexPWM_MPC5744P` | A PWM output synchronized with the sine wave generator (resolver excitation) | FlexPWM, SGEN | |
| `SIUL_RegisterProtection_MPC5744P` | Locks SIUL2 registers, shows that writes to them are ignored, then unlocks them and writes again | LINFlexD | Check `LockedRegisterUnchanged` and `UnlockedRegisterChanged` in the debugger |
| `SPI_MPC5744P` | DSPI_1 master and DSPI_2 slave exchange 0x5678 and 0x1234 | DSPI, SMPU, LINFlexD | |
| `SPI_DMA_MPC5744P` | Transfers a 256-byte buffer over SPI with eDMA | DSPI, eDMA, DMAMUX, AIPS, SMPU, XBAR, LINFlexD | |
| `TSENS_MPC5744P` | Measures the chip temperature with TSENS, using calibration data from test flash | ADC, PIT, LINFlexD | Prints over the UART |
| `XBIC_DMA_MPC5744P` | Injects an error into the DMA-to-SRAM crossbar path and reports what the XBAR integrity checker caught | eDMA, DMAMUX, AIPS, XBIC, LINFlexD | Prints over the UART |

## How the clang builds differ

The clang builds were compared with the GCC builds of all 20 projects
(2026-12-03): the startup code, boot header and reset vector are the same
instruction for instruction, every image matches its HEX and S-record files,
and both program the same peripheral registers (391 across the 20 projects).
What differs:

- **Start files**: clang links no `crtbegin.o`/`crtend.o` and no libgcc
  `__eabi`, so the GCC images copy and clear a few more bytes of `.data` and
  `.bss`. C++ projects need `startup.S` to run `.init_array` themselves (see
  the [LLVM toolchain notes](../../README.md#llvm-toolchain-optional)).
- **Volatile bit-fields**: clang accesses a bit-field of the header's
  registers with the register's declared width (`vuint32_t`: a 32-bit read
  and write), where GCC 4.9 uses a byte or halfword access for a field that
  fills one, as in `LINFlexD_1.BDRL.B.DATA0 = c`. Every access in these
  projects is one the MPC5744P Reference Manual allows. One case is not:
  in UART FIFO mode (`UARTCR[TFBM] = 1`, needed for DMA transmit) any read of
  `BDRL` is an IPS transfer error (Reference Manual Table 52-3), so with
  clang write `BDRL.R` there instead of `BDRL.B.DATA0`.
- **Float compares**: on the e200z4's single-precision FPU, clang calls
  compiler-rt (`__ltsf2`, ...) for `float` comparisons unless
  `-ffinite-math-only` is given, because `efscmp*` treats NaNs and infinities
  as ordinary numbers; GCC always uses `efscmp*`. Arithmetic (`efsadd`,
  `efsmul`, ...) uses the FPU with both.
- **Code size**: at the default `-O0` clang uses fewer 16-bit `se_`
  instructions, so its functions are larger.

## Checking the images before flashing

The llvm-project branch above has a board check that builds every project
with both toolchains in a copy of this checkout, then checks each image
before it goes on the board: ELF, boot header, startup registers, linker map,
and the HEX and S-record files against the ELF. It also compares the GCC and
clang images: startup code, instructions, and the peripheral registers each
function reads and writes, with their widths. Each register access is checked
against the access sizes the reference manual allows.

```bash
/path/to/llvm-project/plans/tools/e200_devkit_check.sh /path/to/DEVKIT-Makefile
```

Name projects after the checkout to check only those. It exits with status 1
on any build failure or error.
