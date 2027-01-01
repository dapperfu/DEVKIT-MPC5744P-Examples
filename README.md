# DEVKIT-MPC5744P-Examples

Example projects for NXP's DEVKIT-MPC5744P development board, with a command-line build system in place of S32 Design Studio. Every example builds with GNU Make or CMake, and with an LLVM toolchain or NXP's GCC. Modeled after the [Arduino Makefile](https://github.com/sudar/Arduino-Makefile) project.

## Features

- **29 example projects** for the MPC5744P, grouped by category in [`examples/`](examples)
- **One command builds everything**: `make` in the repository root, or one CMake build
- **Make and CMake**: every example has a `Makefile` and a `CMakeLists.txt`, and so does every directory above it
- **LLVM or GCC**: clang, ld.lld and compiler-rt (the default), or NXP's `powerpc-eabivle` GCC with `TOOLCHAIN=gcc`
- **Rust versions**: [`examples/rust/`](examples/rust/README.md) has the MPC5744P examples in Rust, sorted by category, and [`rust/`](rust/README.md) has the PAC, runtime, HAL and board crates they are built on
- **ELF, HEX, BIN and S19** outputs, and `make flash` through [opensda](https://github.com/dapperfu/opensda)
- **Debugging lab**: [docs/DEBUGGING.md](docs/DEBUGGING.md) walks through breakpoints, stepping, registers and timing measurements on the board with LLDB and OpenSDA

## Why This Project Exists (or: A Gentle Ribbing of NXP)

Let's be honest: it's 2025, and NXP still expects us to use Eclipse. Eclipse! The IDE that predates modern text editors, predates VS Code, and predates most of the developers using it today. Eclipse, which feels like it was designed during the Mesozoic era and occasionally shows it.

Don't get us wrong—we respect what Eclipse has done for the embedded development world. It's been a faithful workhorse, carrying the burden of cross-compilation setups since many of us were still learning pointer arithmetic. But here we are, in an era where developers expect:
- Fast, responsive IDEs that don't require a coffee break to load
- Modern build systems that don't make us click through 47 dialog boxes
- Command-line interfaces that actually work (yes, we're looking at you, CDT)
- Tools that don't require a PhD in IDE configuration just to change a compiler flag

So we built this Makefile system. Because sometimes, the best solution is the one that's been around since 1976 (GNU Make) combined with the one that's been around since 1971 (bash), rather than trying to wrestle with an IDE that's determined to help you whether you want it or not.

**To NXP**: We love your microcontrollers. We really do. The MPC57xx family is fantastic. But please, for the love of all that is good in embedded development, give us a proper command-line toolchain that doesn't require us to install 8GB of Eclipse to compile a "Hello World" program. We're not asking for much—just the tools, without the Java virtual machine masquerading as an IDE. Until then, we'll be over here, happily building with `make`.

(And if you're reading this, NXP engineers: we know you probably feel the same way. This is a gentle nudge, not a declaration of war. But seriously—command-line tools, please? 🙏)

## Quick Start

```bash
git clone --recurse-submodules https://github.com/dapperfu/DEVKIT-MPC5744P-Examples.git
```

```bash
cd DEVKIT-MPC5744P-Examples
```

Install the toolchain (see [Toolchains](docs/BUILDING.md#toolchains); yes, it comes out of S32 Design Studio), then build every example:

```bash
make
```

or one example:

```bash
make -C examples/basics/Hello_World
```

Each project directory then holds `<Project>.elf`, `.hex`, `.bin` and `.s19`. To program the board:

```bash
make -C examples/basics/Hello_World flash
```

To debug it on the board, follow the lab in [docs/DEBUGGING.md](docs/DEBUGGING.md).

## Building

[docs/BUILDING.md](docs/BUILDING.md) is the full guide. In short, run one of these in the repository root to build every example, or in `examples/<category>` or `examples/<category>/<project>` to build part of them:

| | LLVM | GCC |
|---|---|---|
| make, variables on the command line | `make` | `make TOOLCHAIN=gcc` |
| make, environment variables | `make` | `TOOLCHAIN=gcc make` |
| CMake, `-D` options | `cmake -B build-llvm`, then `cmake --build build-llvm` | `cmake -B build-gcc -DTOOLCHAIN=gcc`, then `cmake --build build-gcc` |

### Variables

Each works as a make command-line variable, an environment variable, or a CMake `-D` option.

| Variable | Description | Default |
|----------|-------------|---------|
| `TOOLCHAIN` | `llvm` or `gcc` | `llvm` |
| `VLE_TOOLCHAIN_DIR` | GCC: directory holding `bin/powerpc-eabivle-gcc` | Auto-detected (`PATH`, then `/usr/local/s32ds-power-linux/powerpc-eabivle-4_9`) |
| `LLVM_TOOLCHAIN_DIR` | LLVM: directory holding `bin/powerpc-unknown-eabi-clang`, `bin/powerpc-unknown-eabi-ld.lld` and the other `powerpc-unknown-eabi-` tools | `/opt/e200-toolchain` (Windows: `C:/e200-toolchain`), then the directory of the `powerpc-unknown-eabi-clang` in `PATH` |
| `VLE_EWL_DIR` | A built EWL C library (`e200_ewl2`), used by both toolchains | Not set: the build compiles the EWL from the `third_party/e200_ewl2` submodule |
| `RAM` | When set, link to run from RAM instead of flash | Not set |
| `SPECS` | EWL specs file | `ewl_c9x_noio.specs` |
| `SYSROOT` | System root (GCC) | `${VLE_EWL_DIR}` |
| `OPENSDA` | The `opensda` client that `make flash` runs | `opensda` in `PATH`, then `bin/opensda` in the default toolchain directory |
| `WARNINGS` | Warning level | `all` |
| `DEBUG_LVL` | Debug level (1-3) | `3` |

Stock clang has no e200 or VLE support. The build looks for one in `/opt/e200-toolchain`, or `C:\e200-toolchain` on Windows ([Windows](docs/BUILDING.md#windows)); anywhere else, `LLVM_TOOLCHAIN_DIR` must point at an LLVM build that has it. [docs/BUILDING.md](docs/BUILDING.md#llvm) says how to build one.

### Make targets

| Target | Description |
|--------|-------------|
| `make` or `make all` | Build every project below the current directory (`.elf`, `.hex`, `.bin`, `.s19`) |
| `make elf`, `hex`, `bin`, `s19` | Build that output only |
| `make clean` | Remove build outputs |
| `make list` | Print the project directories |
| `make flash` | In a project directory: flash to the board (requires [opensda](https://github.com/dapperfu/opensda)) |
| `make rust` | In the repository root: build the Rust examples (LLVM toolchain; see [rust/README.md](rust/README.md)) |

`make -j8` builds several projects at once, and `make -k` carries on after a project fails. `make all` builds the C examples; the Rust examples need the LLVM toolchain and cargo, so they have their own target.

## Repository Layout

```
DEVKIT-MPC5744P-Examples/
├── Makefile                # make all: every example (runs make in examples/)
├── CMakeLists.txt          # CMake build of every example
├── examples/               # C example projects, by category
│   ├── basics/             # Hello_World, Hello_World_PLL, Hello_World_PLL_Interrupt,
│   │                       # Hello_World_FreeRTOS, Blink6, Heartbeat, TickBench
│   ├── analog/             # ADC, TSENS, SGEN_FlexPWM
│   ├── timers/             # eTimer, eTimer_Freq_Measurement
│   ├── communication/      # FlexCAN, LINFlexD LIN master, LIN slave and UART, SPI, SPI_DMA
│   ├── system/             # eDMA, LP_STOP
│   ├── safety/             # FCCU, FLASH_ECC_Error_Injection, SIUL_RegisterProtection, XBIC_DMA
│   ├── llvm-ir/            # RGB_LED_Blink: the programs are LLVM IR (.ll), not C
│   └── applications/       # Benchmark, Benchmark_EWL, Buttons_Pot_CAN, FreeRTOS_XCP,
│                           # Turn_Signal, Fault_Manager, LED_Blink_XCP, XCP_CanFlash,
│                           # FreeRTOS_HIL_Demo
├── make/                   # Shared Makefiles
│   ├── include.mk          # Build rules, included by every project Makefile
│   ├── MPC5744P.mk         # Board configuration
│   ├── common.mk           # Utility functions and OS detection
│   └── subdirs.mk          # Recursion, included by every directory Makefile
├── cmake/                  # Shared CMake modules, the counterparts of make/
│   ├── devkit-toolchain.cmake
│   ├── devkit.cmake
│   ├── MPC5744P.cmake
│   └── devkit-subdirs.cmake
├── platform/MPC5744P/      # Board files
│   ├── Linker_Files/       # Linker scripts (flash and RAM)
│   └── Startup_Code/       # startup.S
├── third_party/e200_ewl2/  # EWL C library sources (git submodule), built by make/ewl.mk
├── tests/                  # toolchain_matrix.py: builds and checks every example with both toolchains
└── docs/                   # BUILDING.md and images
```

Every directory under `examples/` except `examples/rust/`, the Rust versions of the examples, has a `Makefile` and a `CMakeLists.txt`. The Rust examples build with cargo from `rust/`, with `make rust`. Those of the categories and of `examples/` build whatever is below them, so a new project or category is picked up without editing a list.

## Example Projects

[docs/BUILDING.md](docs/BUILDING.md#the-projects) describes what each example does and which peripherals it uses.

| Category | Example | Description |
|----------|---------|-------------|
| `basics` | `Hello_World` | Basic initialization and GPIO |
| `basics` | `Hello_World_PLL` | PLL configuration |
| `basics` | `Hello_World_PLL_Interrupt` | PIT and software interrupts |
| `basics` | `Hello_World_FreeRTOS` | First steps with FreeRTOS: three tasks blink the red, green and blue LED at 0.5, 1 and 2 Hz |
| `basics` | `Blink6` | Five FreeRTOS tasks blink LEDs plugged into header J1 at 2, 4, 8, 16 and 32 Hz |
| `basics` | `Heartbeat` | Eight statically allocated FreeRTOS tasks: four CAN heartbeat counters (U32, U16, U8 up, U8 down) on FlexCAN_0 and the RGB LED at 1, 2 and 4 Hz, with a DBC file, host tests and SIL tests on e200-rs |
| `basics` | `TickBench` | One workload of four FreeRTOS tasks (3000, 1024, 128, 100 Hz) released five ways: 1 kHz and 10 kHz tick, tickless idle, a deadline timer, and both; benchmarked for release latency, jitter, interrupts and CPU use on e200-rs |
| `llvm-ir` | `RGB_LED_Blink` | The same RGB LED blink as `Hello_World_FreeRTOS`, written in LLVM IR (`.ll`) with PIT polling; LLVM toolchain only |
| `analog` | `ADC_MPC5744P` | Analog-to-Digital Converter |
| `analog` | `TSENS_MPC5744P` | Temperature sensor |
| `analog` | `SGEN_FlexPWM_MPC5744P` | FlexPWM synchronized with the sine wave generator |
| `timers` | `eTimer_MPC5744P` | Enhanced Timer |
| `timers` | `eTimer_Freq_Measurement_MPC5744P` | Frequency measurement with eTimer capture |
| `communication` | `FlexCAN_MPC5744P` | CAN bus |
| `communication` | `LINFlexD_UART_MPC5744P` | UART |
| `communication` | `LINFlexD_LIN_Master_MPC5744P` | LIN bus master |
| `communication` | `LINFlexD_LIN_Slave_MPC5744P` | LIN bus slave |
| `communication` | `SPI_MPC5744P` | SPI |
| `communication` | `SPI_DMA_MPC5744P` | SPI with DMA |
| `system` | `eDMA_MPC5744P` | Enhanced Direct Memory Access |
| `system` | `LP_STOP_MPC5744P` | Low-power stop mode |
| `safety` | `FCCU_MPC5744P` | Fault Collection and Control Unit |
| `safety` | `FLASH_ECC_Error_Injection_MPC5744P` | Flash ECC error injection |
| `safety` | `SIUL_RegisterProtection_MPC5744P` | SIUL2 register protection |
| `safety` | `XBIC_DMA_MPC5744P` | Crossbar integrity checker with DMA |
| `applications` | `20Square` | Twenty concurrent square waves (ten FlexPWM + ten GPIO) for timing and jitter on Rev E and in SIL on e200-rs, with five GPIO modes and a shared analysis pipeline |
| `applications` | `Benchmark_MPC5744P` | Times integer and floating-point operations, built with GCC or LLVM, and prints them on the UART ([results on the board](examples/applications/Benchmark_MPC5744P/BENCHMARK_RESULTS.md)) |
| `applications` | `Benchmark_EWL_MPC5744P` | Times the EWL math functions with the `fp` and the `soft` library of the e200z4 in one image, and prints them on the UART |
| `applications` | `Buttons_Pot_CAN_MPC5744P` | Buttons and potentiometer drive the RGB LED and go out in a CAN message, with a DBC file, an XCP server on CAN and its A2L file |
| `applications` | `XCP_CanFlash` | Flash programming over CAN with XCP: a bootloader, an application that hands over to it, and a flash tool for the PC. Programs any other example too |
| `applications` | `FreeRTOS_XCP_MPC5744P` | FreeRTOS with UART, CAN, ADC and an XCP server on CAN |
| `applications` | `FreeRTOS_HIL_Demo_MPC5744P` | The board tests its own PWM, eTimer, ADC, CTU, GPIO, SENT, UART and CAN through jumper wires, on static, tickless FreeRTOS; results on CAN (with a DBC file) and XCP (with the A2L file), and a virtual harness to run the same tests on e200-rs |
| `applications` | `Turn_Signal_MPC5744P` | Turn signal and hazard stalk on FreeRTOS: buttons, potentiometer and RGB LED on CAN (with a DBC file) and UART every 100 ms, and on XCP every millisecond, with the A2L file |
| `applications` | `Fault_Manager_MPC5744P` | Sensor fault and limp-home manager on FreeRTOS: buttons, potentiometer and RGB LED on CAN (with a DBC file) and UART every 100 ms, and on XCP every millisecond, with the A2L file |
| `applications` | `LED_Blink_XCP_MPC5744P` | The three LEDs blink on FreeRTOS at rates set over XCP on CAN, each with an enable; a sine, a square and a sawtooth wave at frequencies set over XCP go out on CAN, and so do the LEDs, the buttons and the potentiometer (with a DBC file); the waves, the buttons and the potentiometer are read over XCP, with the A2L file |

## Creating a New Project

Make a directory in a category, with the sources in `src/` and the headers in `include/`:

```
examples/<category>/MyProject/
├── Makefile
├── CMakeLists.txt
├── src/
│   └── main.c
└── include/
    └── project.h
```

`Makefile`:

```makefile
MCU := MPC5744P

E200MK_DIR := ../../..
include ${E200MK_DIR}/make/include.mk
```

`CMakeLists.txt` (or copy the one of any example):

```cmake
cmake_minimum_required(VERSION 3.15)
set(MCU "MPC5744P")
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")
get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)
include("${E200MK_DIR}/cmake/devkit.cmake")
```

`E200MK_DIR` is the path from the project to the repository root. The directory Makefiles and CMakeLists above the project find it on their own. For a new category, copy the `Makefile` and `CMakeLists.txt` of an existing one.

### Custom Compiler Flags

Set these before the `include` in the project Makefile:

```makefile
MCU := MPC5744P
E200MK_DIR := ../../..

# Custom symbols (-D)
SYMBOLS += MY_FEATURE

# Custom optimization flags (-f)
OPT_FLAGS += no-strict-aliasing

include ${E200MK_DIR}/make/include.mk
```

## Troubleshooting

### Toolchain Not Found

**Error**: `VLE_TOOLCHAIN_DIR not found`

**Solution**: 
1. Verify toolchain is installed in one of the default locations
2. Set `VLE_TOOLCHAIN_DIR` environment variable:
   ```bash
   export VLE_TOOLCHAIN_DIR=/path/to/powerpc-eabivle-4_9
   ```
3. Ensure `powerpc-eabivle-gcc` exists in `${VLE_TOOLCHAIN_DIR}/bin/`

### EWL Not Found

**Error**: `The e200_ewl2 submodule is not checked out`

**Solution**: the build compiles the EWL from the submodule and looks nowhere else. Check it out:
```bash
git submodule update --init third_party/e200_ewl2
```

**Error**: `VLE_EWL_DIR not found`

**Solution**: `VLE_EWL_DIR` is set and names a directory that does not exist. Point it at a built EWL (it holds `EWL_C/include/` and `lib/e200z4/fp/*.a`), or unset it to build the EWL from the submodule.

### Permission Denied

**Error**: `Permission denied` when running compiler

**Solution**: Make toolchain binaries executable:
```bash
chmod +x ${VLE_TOOLCHAIN_DIR}/bin/*
```

### Undefined Reference to `asm`

**Error**: `undefined reference to 'asm'`

**Solution**: Use `__asm__` instead of `asm` for GCC compatibility. This has been fixed in the example projects.

### Files with Spaces Not Found

**Error**: `No rule to make target '...'`

**Solution**: The Makefile now handles spaces in filenames using `find` with `-print0` and `xargs -0`, but Make's pattern rules have limitations. Consider renaming files with spaces to use underscores instead.

### Make Version Too Old

**Error**: `$(file) function requires GNU Make 4.0+`

**Solution**: Upgrade GNU Make:
- Linux: Check version with `make --version`, upgrade via package manager
- macOS: `brew install make` (note: macOS may come with old BSD make; ensure you're using GNU make)
- Windows: Install MinGW with GNU Make 4.0+

To verify you're using GNU Make:
```bash
make --version
# Should show: GNU Make 4.0 or higher
```

### Build Fails with "No such file or directory"

**Error**: Various "No such file or directory" errors

**Solution**: 
1. Ensure all paths are correct (check `E200MK_DIR` in your Makefile)
2. Verify toolchain is fully installed and accessible
3. Check that source files exist in `src/` directory
4. Ensure include directories exist

### Linker Errors

**Error**: Linker cannot find libraries or linker scripts

**Solution**:
1. Verify linker scripts exist in `${E200MK_DIR}/platform/${MCU}/Linker_Files/`
2. Check that `e200_ewl2` directory is properly set and contains libraries
3. Ensure `SPECS` points to a valid specs file in the EWL directory

## Advanced Usage

### Custom Linker Scripts

You can add custom linker scripts:

```makefile
MCU:=MPC5744P
E200MK_DIR:=../../..

# Add custom linker script
SRC_LD += ${PROJ_DIR}/Project_Settings/custom.ld

include ${E200MK_DIR}/make/include.mk
```

### Additional Source Files

Add source files outside the `src/` directory:

```makefile
MCU:=MPC5744P
E200MK_DIR:=../../..

# Add additional source files
SRC_C += ${PROJ_DIR}/legacy/old_code.c

include ${E200MK_DIR}/make/include.mk
```

### Pre-build and Post-build Actions

You can add custom targets:

```makefile
MCU:=MPC5744P
E200MK_DIR:=../../..

include ${E200MK_DIR}/make/include.mk

# Pre-build target
pre-build:
	@echo "Running pre-build steps..."

# Post-build target
post-build: ${ELF}
	@echo "Running post-build steps..."
	${SIZE} ${ELF}

# Make 'all' depend on pre-build
all: pre-build ${ELF} ${HEX} ${BIN} ${S19} post-build
```

## Testing

`tests/toolchain_matrix.py` builds every example with the GNU and the LLVM toolchain outside the source tree and checks each image (boot header, VLE sections, and the HEX, S19 and BIN files against the ELF):

```bash
LLVM_TOOLCHAIN_DIR=/path/to/llvm tests/toolchain_matrix.py
```

## MISRA Check

`misra-tidy.sh` checks the `.c` files of every example, and the headers they include, against MISRA C:2012 with the MISRA addon of [cppcheck](https://cppcheck.sourceforge.io), as an example of a MISRA check in CI or a pre-commit hook. It prints the number of findings per example and the totals by guideline, and writes the findings to `build/misra-tidy/<category>/<project>.txt` as `path:line: rule`:

```bash
./misra-tidy.sh
```

One example:

```bash
./misra-tidy.sh examples/applications/Benchmark_MPC5744P
```

The script needs `cppcheck` in `PATH`, or its command in `CPPCHECK`:

```bash
pipx install cppcheck
```

The exit status is 0 for no findings, 1 for findings, and 2 when cppcheck is missing or cannot check a file. The bundled FreeRTOS kernel is skipped unless `-a` is given. `./misra-tidy.sh -h` lists the options.

The addon covers most rules of MISRA C:2012 but few of its directives, and it reports the rule number without the rule text, which is not public. A deviation is recorded in the source with a comment on the line before the code, as in `include/hw_reg.h` of Benchmark_MPC5744P:

```c
/* cppcheck-suppress misra-c2012-11.4 ; reason */
```

All examples take several minutes: most of the time goes to the NXP register header of each example.

## How It Works

### Build Process

1. **Configuration**: Board-specific config (`make/${MCU}.mk`) sets CPU, flags, linker scripts
2. **Source Discovery**: Automatically finds `.c` and `.S` files in `src/` directory
3. **Compilation**: Each source file compiled to object file with dependency tracking
4. **Linking**: All object files linked into ELF using board-specific linker scripts
5. **Conversion**: ELF converted to HEX, BIN, and S19 formats using `objcopy`

### Key Features

- **Incremental Builds**: Uses dependency files (`.d`) to only rebuild changed sources
- **Argument Files**: Uses `@file` syntax to avoid command-line length limits
- **Space Handling**: Properly handles filenames with spaces using `find -print0`
- **Automatic Detection**: Finds toolchain in common installation locations
- **Flexible Configuration**: Easy to override defaults per-project

## Contributing

This project has one developer and one DEVKIT-MPC5744P. The most useful contribution is to build your existing GCC, Diab or Green Hills code base with the LLVM toolchain, or to run the examples on your own boards and other e200 parts. [CONTRIBUTE.md](CONTRIBUTE.md) says what to test and what to report.

## License

See [LICENSE](LICENSE) file for details.

Copyright (c) 2017, Jed Frey. All rights reserved.

This project is licensed under the BSD 3-Clause License.

## Acknowledgments

- Inspired by the [Arduino Makefile](https://github.com/sudar/Arduino-Makefile) project
- Uses toolchains from NXP's S32 Design Studio (even though we don't use the IDE itself)
- Example projects from NXP's S32DS SDK
- Built for developers who prefer `make` over clicking through Eclipse dialogs

## Acknowledgments

- Inspired by the [Arduino Makefile](https://github.com/sudar/Arduino-Makefile) project
- Uses toolchains from NXP's S32 Design Studio (even though we don't use the IDE itself)
- Example projects from NXP's S32DS SDK
- Built for developers who prefer `make` over clicking through Eclipse dialogs

## Links

- **Repository**: https://github.com/dapperfu/DEVKIT-MPC5744P-Examples
- **S32 Design Studio**: https://www.nxp.com/design/software/development-software/s32-design-studio-ide
  - (Install it, extract the toolchain, then feel free to uninstall it. We won't judge.)
- **MPC5744P Documentation**: https://www.nxp.com/products/processors-and-microcontrollers/power-architecture/mpc57xx-mpc57xxx-mcus/32-bit-mpc574x-family-mcus:MPC574xP
- **opensda** (flash client and GDB server): https://github.com/dapperfu/opensda

---

## Final Thoughts

This project exists because sometimes the simplest solution is the best one. While NXP provides S32 Design Studio with Eclipse, many developers (especially those used to Linux development workflows) prefer the command line. This Makefile system gives you the power of NXP's toolchain without the overhead of a full IDE.

We're not saying Eclipse is bad. We're just saying that in 2025, we have better options. And sometimes, "better" means a 40-year-old build system that actually works reliably.

Happy building! 🛠️

**Note**: This project requires GNU Make 4.0 or later due to use of the `$(file)` function for efficient argument passing to the compiler. If you're using an older version of Make, you'll need to upgrade. Thankfully, upgrading Make is much easier than upgrading Eclipse.
