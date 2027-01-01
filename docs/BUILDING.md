# Building with LLVM or GCC, with make or CMake

Every project in `examples/` builds for the DEVKIT-MPC5744P board
(e200z4251n3 core, VLE code) with either toolchain and either build tool:

- **LLVM**: clang, ld.lld and compiler-rt from an LLVM build with e200 and VLE
  support, with no GCC component (the default)
- **GCC**: NXP's `powerpc-eabivle` GCC 4.9 from S32 Design Studio
  (`TOOLCHAIN=gcc`)

Both use NXP's EWL C library, the board's `startup.S` and the linker scripts in
`platform/MPC5744P/`. The commands are the same in every directory: the
repository root builds every project, `examples/<category>` builds the
projects of that category, and `examples/<category>/<project>` builds one.

## Quick reference

Run these in the repository root to build everything, or in any directory
below it.

| | LLVM | GCC |
| --- | --- | --- |
| make, variables on the command line | `make` | `make TOOLCHAIN=gcc` |
| make, environment variables | `make` | `export TOOLCHAIN=gcc`, then `make` |
| CMake, `-D` options | `cmake -B build-llvm`, then `cmake --build build-llvm` | `cmake -B build-gcc -DTOOLCHAIN=gcc`, then `cmake --build build-gcc` |
| CMake, environment variables | `cmake -B build-llvm`, then `cmake --build build-llvm` | `export TOOLCHAIN=gcc`, then `cmake -B build-gcc` and `cmake --build build-gcc` |

LLVM is the default, and the build looks for it in
`/opt/e200-toolchain` (`C:\e200-toolchain` on [Windows](#windows)), so it
needs no variable when the toolchain is installed there. Installed anywhere else, add
`LLVM_TOOLCHAIN_DIR=/path/to/llvm` (see [Toolchains](#toolchains)).

## Variables

The same names work as make command-line variables (`make NAME=value`), as
environment variables (`NAME=value make`, or `export NAME=value`) and as CMake
`-D` options (`cmake -B <dir> -DNAME=value`).

| Variable | Toolchain | Meaning | Default |
| --- | --- | --- | --- |
| `TOOLCHAIN` | both | `llvm` or `gcc` | `llvm` |
| `VLE_TOOLCHAIN_DIR` | GCC | Directory holding `bin/powerpc-eabivle-gcc` | Found in `PATH`, then `/usr/local/s32ds-power-linux/powerpc-eabivle-4_9`, `third_party/powerpc-eabivle-4_9`, `/usr/local/gcc-4.9.4-vle` |
| `LLVM_TOOLCHAIN_DIR` | LLVM | Directory holding `bin/powerpc-unknown-eabi-clang`, `bin/powerpc-unknown-eabi-ld.lld` and the other `powerpc-unknown-eabi-` tools | `/opt/e200-toolchain` (Windows: `C:/e200-toolchain`), then the directory of the `powerpc-unknown-eabi-clang` in `PATH` |
| `VLE_EWL_DIR` | both | A built EWL C library, `e200_ewl2` (headers and `lib/e200z4/fp/*.a`) | not set: the EWL is built from the `third_party/e200_ewl2` submodule (see [EWL](#ewl)) |
| `RAM` | both | When set, link with `57xx_ram.ld` to run from SRAM | Not set: flash |
| `SPECS` | both | EWL specs file (clang has no specs files; the build applies what the file does) | `ewl_c9x_noio.specs` |
| `SYSROOT` | GCC | System root | `VLE_EWL_DIR` |
| `OPENSDA` | both | The `opensda` client that the `flash` target runs | `opensda` in `PATH`, then `bin/opensda` in the default toolchain directory |
| `WARNINGS` | both | Warning level, passed as `-W<value>` | `all` |
| `DEBUG_LVL` | both | Debug level 1 to 3, passed as `-g<value>` | `3` |

## Toolchains

### GCC

Copy or link `powerpc-eabivle-4_9` from the `build_tools` directory of an S32
Design Studio for Power installation:

```bash
sudo mkdir -p /usr/local/s32ds-power-linux
```

```bash
sudo cp -r /path/to/S32DS_Power/S32DS/build_tools/powerpc-eabivle-4_9 /usr/local/s32ds-power-linux/
```

The build finds it there. Installed anywhere else, name the directory with
`VLE_TOOLCHAIN_DIR`.

### EWL

Both toolchains use NXP's EWL C library. Its sources are a submodule of this
repository, in `third_party/e200_ewl2`:

```bash
git submodule update --init third_party/e200_ewl2
```

The build compiles the libraries it links (`libc99.a`, `libm.a` and `librt.a`
for the default specs file) from those sources with the selected toolchain and
the machine options of the examples. `make/ewl.mk` does that, the first time a
project is built and again when the compiler, its options or the submodule
commit change. The libraries go to `build/e200_ewl2/<toolchain>/lib` for make
and to `e200_ewl2/lib` in the build directory for CMake; nothing is written to
the submodule. In a project directory, `make ewl` builds the libraries alone.

The build looks for the EWL nowhere else. To link a built EWL in place of the
submodule's, such as the one in the `build_tools` directory of S32 Design
Studio, name it with `VLE_EWL_DIR`. The submodule has no sources for
`libhosted.a` (semihosting), so the `*_hosted` specs files need a built EWL.

### LLVM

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
e200 cores. Install or link that `build-e200` directory as
`/opt/e200-toolchain`, where the build looks first, or name it with
`LLVM_TOOLCHAIN_DIR`. The builds use the tools under their target triplet
names (`bin/powerpc-unknown-eabi-clang`, `bin/powerpc-unknown-eabi-ld.lld`,
`bin/powerpc-unknown-eabi-llvm-objcopy`) and do not look for a plain
`bin/clang`. An LLVM build directory has only the plain names and needs the
links:

```bash
for tool in clang clang++ ld.lld llvm-ar llvm-nm llvm-objcopy llvm-objdump llvm-size; do ln -s "$tool" "build-e200/bin/powerpc-unknown-eabi-$tool"; done
```

The
Makefile and CMake builds check that clang accepts `-mcpu=e200z4251n3 -mvle`
and that the builtins exist, and stop with an error otherwise. clang builds for
the board's e200z4251n3 core (VLE only, no SPE, core MPU); NXP GCC has no
`-mcpu` for it and uses `-mcpu=e200z4`, as do the EWL libraries
(`lib/e200z4/fp`). The LLVM build compiles the [EWL](#ewl) with clang and
needs nothing of GCC.

### Windows

The same Makefiles and CMake files build on Linux and on Windows. On Windows:

- The LLVM toolchain is looked for in `C:\e200-toolchain`. Its programs have
  the plain names (`bin\clang.exe`, `bin\ld.lld.exe`,
  `bin\llvm-objcopy.exe`), which the build accepts there or in
  `LLVM_TOOLCHAIN_DIR`. A plain `clang` in `PATH` is still not used.
- [MSYS2](https://www.msys2.org/) provides `make`, `bash` and the POSIX tools
  the recipes run. `C:\msys64\usr\bin` has to be in `PATH`; `make` can then be
  started from PowerShell, cmd or an MSYS2 shell.
- CMake needs the Ninja generator (`cmake -G Ninja -B build-llvm`), and the
  same MSYS2 `make` for the [EWL](#ewl).

The Rust examples and the emulator tests of some examples (`make sil-test`) need
Linux.

## Building with make

GNU Make 4.0 or later is required.

### LLVM

```bash
make
```

With the toolchain outside `/opt/e200-toolchain`, on the command line:

```bash
make LLVM_TOOLCHAIN_DIR=/path/to/llvm
```

or in the environment:

```bash
export LLVM_TOOLCHAIN_DIR=/path/to/llvm
```

```bash
make
```

### GCC

On the command line:

```bash
make TOOLCHAIN=gcc
```

or in the environment, for one command:

```bash
TOOLCHAIN=gcc make
```

or for the whole shell session:

```bash
export TOOLCHAIN=gcc
```

```bash
make
```

With the toolchain outside the places the build looks in, add
`VLE_TOOLCHAIN_DIR` in the same way, and `VLE_EWL_DIR` to link a built EWL:

```bash
make TOOLCHAIN=gcc VLE_TOOLCHAIN_DIR=/path/to/powerpc-eabivle-4_9 VLE_EWL_DIR=/path/to/e200_ewl2
```

A variable on the make command line wins over the environment variable of the
same name.

### Where to run make

| Directory | Builds |
| --- | --- |
| repository root | every project (`make all` is the same as `make`) |
| `examples/` | every project |
| `examples/<category>/` | the projects of that category, for example `make -C examples/communication` |
| `examples/<category>/<project>/` | that project, for example `make -C examples/basics/Hello_World` |

Each directory Makefile runs make in its subdirectories, so targets and
variables given at any level reach every project below.

| Target | What it does |
| --- | --- |
| `all` (the default) | ELF, HEX, BIN and S19 of every project |
| `elf`, `hex`, `bin`, `s19` | that output only |
| `clean` | remove the build outputs |
| `list` | print the project directories |
| `ewl` | in a project directory: build the [EWL](#ewl) libraries the project links |
| `flash` | in a project directory: program and verify the HEX file with [opensda](https://github.com/dapperfu/opensda) (`opensda flash --verify`); this erases the whole code flash. [DEBUGGING.md](DEBUGGING.md) shows how to debug the program afterwards |
| `rust` | in the repository root: build the Rust examples in [`examples/rust/`](../examples/rust/README.md) with the crates in [`rust/`](../rust/README.md) |

`make -j8` builds several projects at once. The build stops at the first
project that fails; `make -k` carries on and builds the rest.

**Switching toolchains**: run `make clean` first. Objects built by one
toolchain are not rebuilt by the other.

## Building with CMake

CMake 3.15 or later is required. A CMake build has two steps: configure a
build directory, which chooses the toolchain, then build it.

### LLVM

```bash
cmake -B build-llvm
```

```bash
cmake --build build-llvm
```

With the toolchain outside `/opt/e200-toolchain`:

```bash
cmake -B build-llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm
```

### GCC

```bash
cmake -B build-gcc -DTOOLCHAIN=gcc
```

```bash
cmake --build build-gcc
```

With the toolchain outside the places the build looks in:

```bash
cmake -B build-gcc -DTOOLCHAIN=gcc -DVLE_TOOLCHAIN_DIR=/path/to/powerpc-eabivle-4_9 -DVLE_EWL_DIR=/path/to/e200_ewl2
```

### Environment variables instead of `-D`

The same names work as environment variables:

```bash
export TOOLCHAIN=gcc
```

```bash
cmake -B build-gcc
```

```bash
cmake --build build-gcc
```

Prefer `-D`. CMake stores `-D` values in the build directory and keeps them
when it re-runs the configure step during `cmake --build` (after a
`CMakeLists.txt` or `cmake/*.cmake` file changes). Environment variables are
not stored, so they must stay set for every later `cmake --build`. A set
environment variable also overrides the `-D` value of the same name: `unset
TOOLCHAIN` before configuring with `-DTOOLCHAIN=...`.

### Where to run CMake

| Source directory | Builds |
| --- | --- |
| repository root | every project |
| `examples/` | every project |
| `examples/<category>/` | the projects of that category: `cmake -S examples/communication -B build-comm` |
| `examples/<category>/<project>/` | that project: `cmake -S examples/basics/Hello_World -B build-hello` |

Other things to know:

- `cmake -G Ninja -B build-llvm` generates Ninja files instead of Makefiles, and
  `cmake --build build-llvm -j8` compiles several files at once.
- **One project of a larger build**: `cmake --build build-llvm --target
  Hello_World.elf`.
- **Targets**: `<project>.elf` builds the ELF and then the HEX, BIN and S19
  files. In a build of one project the other targets are `hex`, `bin`, `s19`,
  `extract_hex`, `extract_bin`, `extract_s19`, `extract_all` (convert an
  existing ELF) and `flash`. In a build of several projects they carry the
  project name: `Hello_World-flash`, `FreeRTOS_XCP_MPC5744P-a2l`.
- **Switching toolchains**: CMake fixes the compiler when a build directory is
  first configured. Give each toolchain its own build directory, as above, or
  reconfigure from scratch with `cmake --fresh -B build -DTOOLCHAIN=gcc ...`
  (CMake 3.24 or later).
- **RAM**: `-DRAM=1` selects the RAM linker script. Any value does, `-DRAM=0`
  included; `cmake -B <dir> -URAM` returns to flash.

## What the build writes

Both build tools write the outputs to the project's own directory:

| File | What it is |
| --- | --- |
| `<Project>.elf` | the linked program |
| `<Project>.hex`, `.s19`, `.bin` | Intel HEX, S-record and raw binary, made from the ELF by `objcopy` (`llvm-objcopy` for LLVM); `make flash` programs the HEX file |
| `<Project>.map` | the linker map (in the build directory with CMake) |

Both toolchains, make and every CMake build directory write
`<Project>.elf/.hex/.s19/.bin` to the same place, so the last build wins. To
keep a GCC and an LLVM build side by side, build them in two checkouts (for
example `git worktree add ../DEVKIT-llvm`).

Each project compiles its own copy of the board's startup code
(`<Project>/startup.o` with make), so one project never reuses an object
another project built with the other toolchain.

## RAM builds

To link for SRAM, for running under a debugger, with either toolchain:

```bash
make RAM=1
```

```bash
cmake -B build-ram -DRAM=1
```

## What differs with clang

- clang has no specs files, so the build applies what the `SPECS` file does:
  `-nostdinc`, `-include lib_c99.prefix` and the EWL libraries. It also defines
  `__PPC_EABI__`, which GCC predefines and the EWL headers need.
- `startup.S` provides `_start`, so the GCC start files and libgcc are not
  linked. GCC's `main` calls `__eabi` from libgcc, which runs C++ static
  constructors; clang does not, so C++ projects need the startup code to run
  `.init_array` itself.
- LLVM's assembler accepts registers as `%r3` or `3`, not as bare `r3` (GNU as
  accepts bare names only with `-mregnames`). Write `%r3` in `.S` files and
  inline assembly; GNU as accepts that too.

## The projects

All of them configure clocks and pins through SIUL2, MC_ME, MC_CGM and PLLDIG,
and service the INTC and the SWT watchdog; "Also uses" lists the other
peripherals each one programs.

| Project (in `examples/`) | What it does | Also uses | Notes |
| --- | --- | --- | --- |
| `basics/Hello_World` | Puts the 16 MHz IRCOSC divided by 10 (1.6 MHz) on CLKOUT, which drives an LED; the red LED shows the program runs | | |
| `basics/Hello_World_PLL` | Runs the PLL at 160 MHz and puts PLL/10 (16 MHz) on CLKOUT | | |
| `basics/Hello_World_PLL_Interrupt` | PLL at 160 MHz, three PIT channels with different periods and a software interrupt, each toggling an LED | PIT | |
| `basics/Hello_World_FreeRTOS` | Three FreeRTOS tasks, one for each colour of the RGB LED: red blinks at 0.5 Hz, green at 1 Hz and blue at 2 Hz. The FreeRTOS example to read first | PIT, INTC | Nothing to connect. See its `description.txt` |
| `basics/Blink6` | Five FreeRTOS tasks, one for each LED on header J1: J1-12 blinks at 2 Hz, and each next pin twice as fast, down to J1-04 at 32 Hz. J1-16 (PB6) is held low as the LEDs' common return | PIT, INTC | LEDs in J1-04 to J1-16, driven from the high side. J1-14 (PE7) is input only, so its LED stays dark. Pins of the Rev E1 board: `reference/DEVKIT-MPC5744P_RevE1_Headers.md`. See its `description.txt` |
| `basics/Heartbeat` | Four CAN heartbeats on FlexCAN_0 (0x101 U32 every 10 ms, 0x102 U16 every 100 ms, 0x104 U8 up every 1 s, 0x105 U8 down every 2 s, big-endian, 500 kbit/s) and the RGB LED at 1, 2 and 4 Hz, from eight FreeRTOS tasks with static allocation only. `make unit-test`, `make dbc-test` and `make sil-test` test it | FlexCAN_0, PIT, INTC | A CAN node that acknowledges, at 500 kbit/s; 12 V at the barrel jack on Rev E (`make BOARD_REV=B` for Rev B). See its `README.md` and `Heartbeat.dbc` |
| `basics/TickBench` | The same four periodic FreeRTOS tasks (3000, 1024, 128 and 100 Hz, on the RGB LED) in five variants that differ in how the kernel keeps time: `tick1k`, `tick10k`, `idle1k` (tickless idle), `timer1k` (deadline-timer releases) and `tickless` (both). `make VARIANT=...` builds one, `make bench` compares all five on e200-rs | PIT, INTC | Nothing to connect; a logic analyser on PC11 to PC13 for the pin timing. See its `README.md` |
| `analog/ADC_MPC5744P` | Scans ADC1_AN6 continuously and drives the RGB LED from the result | ADC | |
| `applications/20Square` | Ten autonomous FlexPWM outputs (4 MHz–125 kHz) and ten CPU-driven GPIO outputs (1–512 Hz), five GPIO modes, measured CPU workloads, host jitter analysis and SIL tests on e200-rs | FlexPWM, PIT, STM, SIUL2, FreeRTOS (static) | `make unit-test`, `make check`, `make bench`. Pins in `reference/pinmux.md`. See its `README.md` |
| `applications/Benchmark_MPC5744P` | Times integer, `float` and `double` operations and prints one line per benchmark on the UART: `float` with the core's instructions and with library calls, built with GCC or LLVM to compare the two on the board | PIT, LINFlexD | `make toolchains` builds `toolchains/gcc.elf` and `toolchains/llvm.elf`. No interrupts. See its `description.txt` |
| `applications/Benchmark_EWL_MPC5744P` | Times the math functions of the EWL C library (`sqrtf`, `sinf`, `powf` ..., and their `double` versions) and prints one line per benchmark on the UART: each function from `lib/e200z4/fp` and from `lib/e200z4` (soft), both in one image | PIT, LINFlexD | Links each library into its own relocatable object with `ld -r`. `make toolchains` builds `toolchains/gcc.elf` and `toolchains/llvm.elf`. No interrupts. See its `description.txt` |
| `applications/Buttons_Pot_CAN_MPC5744P` | SW1 toggles the blue LED, SW2 the red LED, and the potentiometer dims the green LED; buttons, potentiometer and LEDs go out in CAN message 0x120 every 10 ms, and an XCP server on CAN reads them | ADC, PIT, FlexCAN | `Buttons_Pot_CAN_MPC5744P.dbc` describes the message, `make a2l` (CMake: `--target a2l`) writes the A2L file. Needs another node on the bus. See its `description.txt` |
| `applications/XCP_CanFlash` | The program of `Buttons_Pot_CAN_MPC5744P`, which an XCP flash tool can replace over CAN while it runs. An XCP bootloader at 0x00F98000 erases and programs the flash | ADC, PIT, FlexCAN, C55FMC, MC_RGM | Builds the bootloader in `XCP_CanFlash_Boot/` too, with its own `FLASH_LD`. `make flash-boot` programs it once over USB, `make flash-can CAN=can0` programs the application over CAN, `make sim-test` tests it in e200-sim. See its `description.txt` |
| `system/eDMA_MPC5744P` | Copies "Hello World" from one buffer to another with eDMA | eDMA, AIPS, SMPU, LINFlexD | Watch `TCD0_SourceData` and `TCD0_Destination` in the debugger |
| `timers/eTimer_MPC5744P` | PLL1 at the maximum frequency and PLL0 at 50 MHz; an eTimer interrupt blinks an LED | eTimer | |
| `timers/eTimer_Freq_Measurement_MPC5744P` | Measures an input signal's period with eTimer capture 1 and 2 | eTimer, PIT, LINFlexD | Prints over the UART |
| `safety/FCCU_MPC5744P` | SW1 injects a fault: the MCU goes to SAFE mode and flashes the red LED; SW2 clears it | FCCU | |
| `safety/FLASH_ECC_Error_Injection_MPC5744P` | Over-programs flash to cause a single-bit or multi-bit ECC error | C55FMC, MEMU, FCCU, LINFlexD | Pick the error type in the option at the end of `main` |
| `communication/FlexCAN_MPC5744P` | Sends the CAN message "Hello" | FlexCAN, LINFlexD | `DEVKIT` and `LOOPBACK` in `include/can.h` pick the board and loopback mode |
| `applications/FreeRTOS_XCP_MPC5744P` | FreeRTOS tasks: an 8 bit counter every second on the UART and CAN 0x100, the ADC value and LED colour on CAN 0x101, and an XCP server on CAN to read them | PIT, INTC, FlexCAN, LINFlexD, ADC | `make a2l` (CMake: `--target a2l`) writes the A2L file. See its `description.txt` |
| `applications/Turn_Signal_MPC5744P` | FreeRTOS tasks: SW1 and SW2 are a turn signal stalk (hold, tap for a lane change, both for the hazard lights), the red and blue LED are the lamps and the potentiometer sets the flash rate; CAN 0x140 and 0x141 and a UART line every 100 ms, and an XCP server on CAN with a 1 ms event to measure and calibrate | PIT, INTC, FlexCAN, LINFlexD, ADC | `Turn_Signal_MPC5744P.dbc` describes the messages, `make` also writes the A2L file. Needs another node on the bus. See its `description.txt` |
| `applications/Fault_Manager_MPC5744P` | FreeRTOS tasks: the potentiometer is a sensor with a valid range; a fault is confirmed after a time and replaced by a substitute value until the sensor has healed, SW1 clears the fault memory, SW2 simulates an open circuit, the LED shows the state; CAN 0x150 and 0x151 and a UART line every 100 ms, and an XCP server on CAN with a 1 ms event to measure and calibrate | PIT, INTC, FlexCAN, LINFlexD, ADC | `Fault_Manager_MPC5744P.dbc` describes the messages, `make` also writes the A2L file. Needs another node on the bus. See its `description.txt` |
| `applications/LED_Blink_XCP_MPC5744P` | FreeRTOS tasks: the red, green and blue LED blink, each at the rate of an XCP parameter (`red_rate`, `green_rate`, `blue_rate`, in Hz) and with an enable (`red_enabled`, `green_enabled`, `blue_enabled`); a sine, a square and a sawtooth wave, each with a frequency in Hz (`sine_freq`, `square_freq`, `sawtooth_freq`), in CAN message 0x170; the LEDs, the buttons and the potentiometer in CAN message 0x171; an XCP server on CAN to set them and to read the waves, the buttons and the potentiometer, with a 10 ms event | PIT, INTC, FlexCAN, ADC | `LED_Blink_XCP_MPC5744P.dbc` describes the messages, `make` also writes the A2L file. The LEDs blink without a bus. See its `description.txt` |
| `communication/LINFlexD_UART_MPC5744P` | Sends a string to a PC terminal over LINFlexD_1 and the USB port | LINFlexD | |
| `communication/LINFlexD_LIN_Master_MPC5744P` | LIN master: sends "Hello", then asks the slave for "World" | LINFlexD | Needs a second board running the slave |
| `communication/LINFlexD_LIN_Slave_MPC5744P` | LIN slave: receives "Hello" and answers "World" | LINFlexD | Needs a second board running the master |
| `system/LP_STOP_MPC5744P` | Enters STOP0 mode; a PIT interrupt after 1 s wakes it and toggles the blue LED | PIT, WKPU | Gets stuck under the P&E debugger: flash it, disconnect, and reset the board |
| `analog/SGEN_FlexPWM_MPC5744P` | A PWM output synchronized with the sine wave generator (resolver excitation) | FlexPWM, SGEN | |
| `safety/SIUL_RegisterProtection_MPC5744P` | Locks SIUL2 registers, shows that writes to them are ignored, then unlocks them and writes again | LINFlexD | Check `LockedRegisterUnchanged` and `UnlockedRegisterChanged` in the debugger |
| `communication/SPI_MPC5744P` | DSPI_1 master and DSPI_2 slave exchange 0x5678 and 0x1234 | DSPI, SMPU, LINFlexD | |
| `communication/SPI_DMA_MPC5744P` | Transfers a 256-byte buffer over SPI with eDMA | DSPI, eDMA, DMAMUX, AIPS, SMPU, XBAR, LINFlexD | |
| `analog/TSENS_MPC5744P` | Measures the chip temperature with TSENS, using calibration data from test flash | ADC, PIT, LINFlexD | Prints over the UART |
| `safety/XBIC_DMA_MPC5744P` | Injects an error into the DMA-to-SRAM crossbar path and reports what the XBAR integrity checker caught | eDMA, DMAMUX, AIPS, XBIC, LINFlexD | Prints over the UART |

## How the clang builds differ

The clang builds were compared with the GCC builds of all 20 projects
(2026-12-03): the startup code, boot header and reset vector are the same
instruction for instruction, every image matches its HEX and S-record files,
and both program the same peripheral registers (391 across the 20 projects).
What differs:

- **Start files**: clang links no `crtbegin.o`/`crtend.o` and no libgcc
  `__eabi`, so the GCC images copy and clear a few more bytes of `.data` and
  `.bss`. C++ projects need `startup.S` to run `.init_array` themselves (see
  the [LLVM toolchain notes](#what-differs-with-clang)).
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
/path/to/llvm-project/plans/tools/e200_devkit_check.sh /path/to/DEVKIT-MPC5744P-Examples
```

Name projects after the checkout to check only those. It exits with status 1
on any build failure or error. The script was written for the layout before the
examples moved into `examples/<category>/`; check that it finds them.
