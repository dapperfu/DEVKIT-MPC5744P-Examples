# DEVKIT-Makefile

A comprehensive build system for NXP's DEVKIT-MPC57xx development boards, providing a command-line alternative to S32 Design Studio. Modeled after the [Arduino Makefile](https://github.com/sudar/Arduino-Makefile) project, this toolchain enables building embedded projects using GNU Make.

## Features

- ✅ **Cross-compilation support**: PowerPC EABIVLE GCC toolchain integration
- ✅ **LLVM toolchain option**: `TOOLCHAIN=llvm` builds with clang, ld.lld and compiler-rt, no GCC needed
- ✅ **CMake support**: Every example also has a minimal `CMakeLists.txt` using shared modules in `cmake/`
- ✅ **Rust versions**: [`rust/`](rust/README.md) has every MPC5744P example in Rust, with a PAC, runtime, HAL and board crate
- ✅ **Multiple output formats**: Generate ELF, HEX, BIN, and S19 files
- ✅ **Automatic toolchain detection**: Finds installed toolchains automatically
- ✅ **Complete example projects**: 19+ working examples for MPC5744P
- ✅ **Flexible project structure**: Minimal Makefile required per project
- ✅ **Flash programming support**: Integrated with opensda_flasher
- ✅ **Space-aware file handling**: Properly handles filenames with spaces
- ✅ **Clean build system**: Uses GNU Make 4.0+ features for efficient builds
- ✅ **Dependency tracking**: Automatic `.d` file generation for incremental builds
- ✅ **Multi-board support**: MPC5744P fully supported, MPC5748G configuration included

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

## Supported Boards

- **MPC5744P**: Fully supported with 19 example projects
- **MPC5748G**: Configuration files included (examples in progress)

## Requirements

### Build Tools

- **GNU Make 4.0 or later**: Required for `$(file)` function support
  - Linux: Usually pre-installed (`make --version` to check)
  - Windows: Use [MinGW](https://nuwen.net/mingw.html) or install via package manager
  - macOS: `brew install make` (ensure using GNU make, not BSD make)
  - To verify: `make --version` should show "GNU Make 4.0" or higher

- **Bash shell**: Used for better variable expansion in recipes
  - Linux/macOS: Usually pre-installed
  - Windows: Included with Git Bash, MinGW, or WSL
  - macOS: Pre-installed (though it might be old; consider updating via Homebrew)

### Cross-Compilation Toolchain

You need the PowerPC EABIVLE GCC toolchain. The Makefile will automatically search for it in these locations:

1. `/usr/local/s32ds-power-linux/powerpc-eabivle-4_9` (new standard location)
2. `${E200MK_DIR}/powerpc-eabivle-4_9` (project directory)
3. `/usr/local/gcc-4.9.4-vle` (legacy common Linux install location)
4. `/home/jed/Downloads/extract_S32DS_Power_Linux/.../powerpc-eabivle-4_9` (default S32DS path)

**Option 1: Install from S32 Design Studio (Recommended)**

Copy the toolchain from your S32DS installation to the new standard location:

```bash
# Linux - New standard directory structure
mkdir -p /usr/local/s32ds-power-linux
cp -r /path/to/S32DS_Power_v2.1/S32DS/build_tools/powerpc-eabivle-4_9 /usr/local/s32ds-power-linux/
cp -r /path/to/S32DS_Power_v2.1/S32DS/build_tools/e200_ewl2 /usr/local/s32ds-power-linux/

# Or symlink to avoid duplication
mkdir -p /usr/local/s32ds-power-linux
ln -s /path/to/S32DS_Power_v2.1/S32DS/build_tools/powerpc-eabivle-4_9 /usr/local/s32ds-power-linux/
ln -s /path/to/S32DS_Power_v2.1/S32DS/build_tools/e200_ewl2 /usr/local/s32ds-power-linux/
```

For legacy installations:
```bash
# Legacy locations (still supported)
cp -r /path/to/S32DS_Power_v2.1/S32DS/build_tools/powerpc-eabivle-4_9 /usr/local/gcc-4.9.4-vle
cp -r /path/to/S32DS_Power_v2.1/S32DS/build_tools/e200_ewl2 /usr/local/e200_ewl2
```

**Option 2: Manual Installation**

Extract the toolchain to one of the default paths listed above, or set environment variables:

```bash
export VLE_TOOLCHAIN_DIR=/path/to/powerpc-eabivle-4_9
export VLE_EWL_DIR=/path/to/e200_ewl2
```

**Option 3: Use the Toolchain from Eclipse** (Yes, You Still Need It)

Ironically, despite our complaints about Eclipse, you'll still need to install S32 Design Studio to get the toolchain. But here's the thing: you can install it, extract the toolchain, and then immediately uninstall Eclipse. The toolchain is what matters, not the 8GB Java runtime it comes bundled with.

### LLVM Toolchain (Optional)

Instead of GCC, the examples can be built with clang, ld.lld and compiler-rt:

```bash
cd Examples/MPC5744P/Hello_World
TOOLCHAIN=llvm LLVM_TOOLCHAIN_DIR=/path/to/llvm make
```

`LLVM_TOOLCHAIN_DIR` is the directory holding `bin/clang`, `bin/ld.lld` and `bin/llvm-objcopy`. Without it, the Makefile uses the `clang` in `PATH`. Stock clang releases do not support the e200 cores or VLE, so this needs an LLVM build with:

- clang accepting `--target=powerpc-unknown-eabi -mcpu=e200z4251n3 -mvle` (the MPC5744P core; GCC builds with `-mcpu=e200z4`)
- compiler-rt builtins for that target, found by `clang -print-libgcc-file-name`

The Makefile checks both and stops with an error if either is missing. The GNU tools are not used at all. The EWL is still needed; its prebuilt libraries are linked from the same multilib directory GCC uses (`lib/e200z4/fp` for the MPC5744P).

What differs from the GCC build:

- clang has no specs files, so `include.mk` applies what the `SPECS` file does: `-nostdinc`, `-include lib_c99.prefix` and the EWL libraries. It also defines `__PPC_EABI__`, which GCC predefines and the EWL headers need.
- `startup.S` provides `_start`, so the GCC start files and libgcc are not linked. GCC's `main` calls `__eabi` from libgcc, which runs C++ static constructors; clang does not, so C++ projects need the startup code to run `.init_array` itself.
- LLVM's assembler accepts registers as `%r3` or `3`, not as bare `r3` (GNU as accepts bare names only with `-mregnames`). Write `%r3` in `.S` files and inline assembly; GNU as accepts that too.
- Object files from one toolchain are not rebuilt by the other. Run `make clean` when switching `TOOLCHAIN`.

The CMake builds take the same `TOOLCHAIN` and `LLVM_TOOLCHAIN_DIR` settings, best given as `-D` options when configuring (see [Choosing GCC or clang](#choosing-gcc-or-clang)):

```bash
cd Examples/MPC5744P/Hello_World
cmake -B build-llvm -DTOOLCHAIN=llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm
cmake --build build-llvm
```

### Embedded Wrapper Library (EWL)

The EWL (e200_ewl2) provides standard library functions. It should be located alongside or specified via `VLE_EWL_DIR`. The EWL is typically included with S32 Design Studio.

## Quick Start

### 1. Clone or Download

```bash
git clone https://github.com/dapperfu/DEVKIT-Makefile.git
cd DEVKIT-Makefile
```

### 2. Install Toolchain

See [Cross-Compilation Toolchain](#cross-compilation-toolchain) section above. Yes, you'll likely need to download S32 Design Studio first. We're sorry. Blame NXP.

### 3. Build an Example

```bash
cd Examples/MPC5744P/Hello_World
make
```

This will generate:
- `Hello_World.elf` - Executable and Linkable Format
- `Hello_World.hex` - Intel HEX format
- `Hello_World.bin` - Raw binary
- `Hello_World.s19` - Motorola S-record

### 4. Flash to Board

```bash
make flash
```

Requires [opensda_flasher](https://github.com/dapperfu/opensda_flasher) to be installed.

## Project Structure

Each project follows a standard structure:

```
ProjectName/
├── Makefile          # Minimal project Makefile
├── CMakeLists.txt    # Minimal project CMakeLists.txt (optional)
├── src/              # C source files (.c, .S)
├── include/          # Header files (.h)
└── Project_Settings/ # Optional linker scripts and configs
```

## Creating a New Project

### Minimal Makefile

Create a `Makefile` in your project directory:

```makefile
MCU:=MPC5744P

E200MK_DIR:=../../..
include ${E200MK_DIR}/include.mk
```

Replace `../../..` with the relative path from your project to the DEVKIT-Makefile root.

### Minimal CMakeLists.txt

To build with CMake as well, copy the `CMakeLists.txt` of any example. Its core is:

```cmake
cmake_minimum_required(VERSION 3.15)
set(MCU "MPC5744P")
get_filename_component(E200MK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
include("${E200MK_DIR}/cmake/devkit-toolchain.cmake")
get_filename_component(PROJ_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
project(${PROJ_NAME} C ASM)
include("${E200MK_DIR}/cmake/devkit.cmake")
```

CMake needs `project()` in the project's own file, so the toolchain module comes before it and the build rules after it.

### Project Directory Structure

```
MyProject/
├── Makefile
├── src/
│   ├── main.c
│   └── platform.c
└── include/
    └── project.h
```

### Example Project Makefile

For a project at `Examples/MPC5744P/MyProject/`, use:

```makefile
MCU:=MPC5744P

E200MK_DIR:=../../..
include ${E200MK_DIR}/include.mk
```

## Build Targets

The Makefile provides several build targets:

| Target | Description | Output Files |
|--------|-------------|--------------|
| `make` or `make all` | Build all formats | `.elf`, `.hex`, `.bin`, `.s19` |
| `make elf` | Build ELF only | `.elf` |
| `make hex` | Build HEX only | `.hex` |
| `make bin` | Build binary only | `.bin` |
| `make s19` | Build S19 only | `.s19` |
| `make flash` | Flash to board | (requires opensda_flasher) |
| `make clean` | Remove build artifacts | (removes all outputs) |

## Building with CMake

Every example has a `CMakeLists.txt` next to its `Makefile`. It builds the same sources with the same flags, startup code and linker scripts, and writes the `.elf`, `.hex`, `.bin` and `.s19` files to the project directory, as `make` does. The `.map` file goes in the build directory. CMake 3.15 or later is required.

### Configure and Build

A CMake build has two steps: configure a build directory, then build it.

```bash
cd Examples/MPC5744P/Hello_World
cmake -B build          # configure: choose the toolchain and write build/
cmake --build build     # build: compile, link, write the ELF, HEX, BIN and S19
```

- `cmake -G Ninja -B build` generates Ninja files instead of Makefiles.
- `cmake --build build -j8` compiles several files at once.
- `cmake -S Examples/MPC5744P/Hello_World -B <dir>` configures a project from any directory.

### Choosing GCC or clang

The toolchain is chosen when the build directory is configured, from these variables:

| Variable | GNU (GCC) | LLVM (clang) |
|----------|-----------|--------------|
| `TOOLCHAIN` | `gcc`, the default; can be left out | `llvm`, required |
| `VLE_TOOLCHAIN_DIR` | Directory holding `bin/powerpc-eabivle-gcc`. Only needed when [auto-detection](#cross-compilation-toolchain) fails | Not used |
| `LLVM_TOOLCHAIN_DIR` | Not used | Directory holding `bin/clang`, `bin/ld.lld` and `bin/llvm-objcopy`. Needed unless an e200-capable clang is first in `PATH`; a stock clang is rejected at configure |
| `VLE_EWL_DIR` | EWL directory. Only needed when auto-detection fails | Same as GCC: both toolchains link the EWL |

Give them as `-D` options on the configure command.

GNU (GCC):

```bash
cmake -B build-gcc
cmake --build build-gcc
```

GNU (GCC) installed outside the auto-detected locations:

```bash
cmake -B build-gcc -DVLE_TOOLCHAIN_DIR=/path/to/powerpc-eabivle-4_9 -DVLE_EWL_DIR=/path/to/e200_ewl2
cmake --build build-gcc
```

LLVM (clang):

```bash
cmake -B build-llvm -DTOOLCHAIN=llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm
cmake --build build-llvm
```

CMake stores `-D` values in the build directory's `CMakeCache.txt`. CMake re-runs the configure step on its own during `cmake --build` after a `CMakeLists.txt` or `cmake/*.cmake` file changes, and the stored values keep the build on its toolchain.

#### Environment variables instead of `-D`

The same names work as environment variables, as with `make`. They are not stored in the cache, so they must stay set for every `cmake --build` as well as for the configure:

```bash
export TOOLCHAIN=llvm
export LLVM_TOOLCHAIN_DIR=/path/to/llvm
cmake -B build-llvm
cmake --build build-llvm
```

A one-shot `TOOLCHAIN=llvm cmake -B build-llvm` builds once. When CMake later re-runs the configure step without the variables, it falls back to GCC settings with the clang compiler, and the build fails with `clang: error: unsupported option '-mvle' for target 'x86_64-unknown-linux-gnu'`.

A set environment variable overrides the `-D` value. Unset an exported `TOOLCHAIN` (`unset TOOLCHAIN`) before configuring with `-DTOOLCHAIN=...`.

#### Switching Toolchains

CMake fixes the compiler when a build directory is first configured. Re-running `cmake -B build -DTOOLCHAIN=llvm` on a GCC build directory fails. To switch:

- Give each toolchain its own build directory (`build-gcc` and `build-llvm`, as above). Both write the `.elf`, `.hex`, `.bin` and `.s19` to the project directory, so the last build wins.
- Or reconfigure one build directory from scratch with `--fresh` (CMake 3.24 or later), which discards its cache:

  ```bash
  cmake --fresh -B build -DTOOLCHAIN=llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm
  cmake --fresh -B build -DTOOLCHAIN=gcc
  ```

- Or delete the build directory (`rm -rf build`) and configure again.

### Other Build Options

The other variables of the Makefile build also apply, as `-D` options or environment variables: `RAM`, `SYSROOT`, `SPECS`, `WARNINGS` and `DEBUG_LVL` (see [Environment Variables](#environment-variables)). `SYSROOT` only affects GCC builds.

- `-DRAM=1` links with `57xx_ram.ld` to run from SRAM. Any value selects RAM, `-DRAM=0` included. Return to flash with `cmake -B build -URAM`, or use a separate build directory.
- Targets: the default target builds the ELF and then the HEX, BIN and S19 files. `extract_hex`, `extract_bin`, `extract_s19` and `extract_all` convert an existing ELF, and `flash` flashes it (requires opensda_flasher).

### Shared CMake Modules

The shared logic lives in `cmake/`:

| File | Role | Makefile counterpart |
|------|------|----------------------|
| `cmake/devkit-toolchain.cmake` | Toolchain selection and compilers, included before `project()` | toolchain part of `include.mk` |
| `cmake/devkit.cmake` | Flags, sources, ELF target and HEX/BIN/S19 outputs, included after `project()` | build part of `include.mk` |
| `cmake/MPC5744P.cmake` | Board configuration | `MPC5744P.mk` |

### Building Every Example with CMake

With GCC:

```bash
cd Examples/MPC5744P
for dir in */; do
    (cmake -S "$dir" -B "$dir/build-gcc" && cmake --build "$dir/build-gcc" && echo "✓ $dir") || echo "✗ $dir"
done
```

With clang:

```bash
cd Examples/MPC5744P
for dir in */; do
    (cmake -S "$dir" -B "$dir/build-llvm" -DTOOLCHAIN=llvm -DLLVM_TOOLCHAIN_DIR=/path/to/llvm \
        && cmake --build "$dir/build-llvm" && echo "✓ $dir") || echo "✗ $dir"
done
```

## Configuration

### Environment Variables

| Variable | Description | Default |
|----------|-------------|---------|
| `TOOLCHAIN` | `gcc` or `llvm` (see [LLVM Toolchain](#llvm-toolchain-optional)) | `gcc` |
| `VLE_TOOLCHAIN_DIR` | Path to PowerPC GCC toolchain | Auto-detected (checks `/usr/local/s32ds-power-linux/powerpc-eabivle-4_9` first) |
| `LLVM_TOOLCHAIN_DIR` | Path to the LLVM toolchain (directory holding `bin/clang`), used when `TOOLCHAIN=llvm` | Directory of `clang` in `PATH` |
| `VLE_EWL_DIR` | Path to Embedded Wrapper Library | Auto-detected (checks `/usr/local/s32ds-power-linux/e200_ewl2` first, then `${E200MK_DIR}/e200_ewl2`) |
| `SYSROOT` | System root directory | `${VLE_EWL_DIR}` |
| `SPECS` | Specs file for linker | `ewl_c9x_noio.specs` |
| `WARNINGS` | Warning level | `all` |
| `DEBUG_LVL` | Debug level (1-3) | `3` |
| `RAM` | Use RAM linker script instead of flash | (not set, uses flash) |

With CMake, give these as `-D` options when configuring (see [Choosing GCC or clang](#choosing-gcc-or-clang)).

### Board-Specific Configuration

Board configurations are in `${MCU}.mk` files (e.g., `MPC5744P.mk`). These define:

- CPU architecture
- Compiler flags
- Linker scripts
- Startup code
- Memory configuration

### Custom Compiler Flags

You can override or extend flags in your project Makefile:

```makefile
MCU:=MPC5744P
E200MK_DIR:=../../..

# Custom symbols
SYMBOLS += MY_FEATURE
SYMBOLS += DEBUG_MODE

# Custom optimization flags
OPT_FLAGS += O2
OPT_FLAGS += no-strict-aliasing

# Custom machine options (if needed)
# MACH_OPTS += soft-float  # Uncomment for soft-float instead of hard-float

include ${E200MK_DIR}/include.mk
```

### Building for RAM Execution

To build a project that runs from RAM instead of flash:

```bash
RAM=1 make
```

Or set it in your Makefile:

```makefile
MCU:=MPC5744P
E200MK_DIR:=../../..
RAM:=1

include ${E200MK_DIR}/include.mk
```

## Example Projects

[Examples/MPC5744P/README.md](Examples/MPC5744P/README.md) describes each example and how to build it with GCC and with clang, with make or CMake.

The repository includes 19+ working examples for MPC5744P:

| Example | Description |
|---------|-------------|
| `Hello_World` | Basic initialization and GPIO example |
| `Hello_World_PLL` | PLL configuration example |
| `Hello_World_PLL_Interrupt` | Interrupt handling example |
| `ADC_MPC5744P` | Analog-to-Digital Converter |
| `eDMA_MPC5744P` | Enhanced Direct Memory Access |
| `eTimer_MPC5744P` | Enhanced Timer functionality |
| `eTimer_Freq_Measurement_MPC5744P` | Timer frequency measurement |
| `FlexCAN_MPC5744P` | CAN bus communication |
| `LINFlexD_UART_MPC5744P` | UART communication |
| `LINFlexD_LIN_Master_MPC5744P` | LIN bus master |
| `LINFlexD_LIN_Slave_MPC5744P` | LIN bus slave |
| `SPI_MPC5744P` | SPI communication |
| `SPI_DMA_MPC5744P` | SPI with DMA |
| `FLASH_ECC_Error_Injection_MPC5744P` | Flash ECC error testing |
| `FCCU_MPC5744P` | Fault Collection and Control Unit |
| `TSENS_MPC5744P` | Temperature sensor |
| `XBIC_DMA_MPC5744P` | Crossbar interconnect DMA |
| `LP_STOP_MPC5744P` | Low-power stop mode |
| `SIUL_RegisterProtection_MPC5744P` | System Integration Unit register protection |
| `SGEN_FlexPWM_MPC5744P` | FlexPWM synchronized with the sine wave generator |

### Building All Examples

`make` in `Examples/MPC5744P` builds every example (`make -j8` builds several at once); add `TOOLCHAIN=llvm` to build them with LLVM:

```bash
cd Examples/MPC5744P
TOOLCHAIN=llvm LLVM_TOOLCHAIN_DIR=/path/to/llvm make
```

To test all examples:

```bash
cd Examples/MPC5744P
for dir in */; do
    if [ -f "$dir/Makefile" ]; then
        echo "Building $dir..."
        (cd "$dir" && make clean && make && echo "✓ $dir") || echo "✗ $dir"
    fi
done
```

### Rust Versions

[rust/README.md](rust/README.md) covers Rust versions of all 20 examples, built with the same LLVM toolchain (`LLVM_TOOLCHAIN_DIR`). `make` in `rust/` writes each example's `.elf`, `.hex`, `.s19`, `.bin` and `.map` to `rust/out/`:

```bash
cd rust
LLVM_TOOLCHAIN_DIR=/path/to/llvm make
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

**Error**: `VLE_EWL_DIR not found`

**Solution**: 
1. Verify EWL is installed or set `VLE_EWL_DIR`:
   ```bash
   export VLE_EWL_DIR=/path/to/e200_ewl2
   ```
2. Ensure the directory exists and contains `EWL_C/include/`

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
1. Verify linker scripts exist in `${E200MK_DIR}/${MCU}/Linker_Files/`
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

include ${E200MK_DIR}/include.mk
```

### Additional Source Files

Add source files outside the `src/` directory:

```makefile
MCU:=MPC5744P
E200MK_DIR:=../../..

# Add additional source files
SRC_C += ${PROJ_DIR}/legacy/old_code.c

include ${E200MK_DIR}/include.mk
```

### Pre-build and Post-build Actions

You can add custom targets:

```makefile
MCU:=MPC5744P
E200MK_DIR:=../../..

include ${E200MK_DIR}/include.mk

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

### Debugging

To get verbose build output:

```bash
make V=1
```

Or modify your Makefile to always show commands:

```makefile
MCU:=MPC5744P
E200MK_DIR:=../../..

# Show commands being executed
VERBOSE := 1

include ${E200MK_DIR}/include.mk
```

## Development

### Contributing

Contributions are welcome! Please:

1. Fork the repository
2. Create a feature branch (`git checkout -b feature/amazing-feature`)
3. Test your changes with multiple examples
4. Ensure your changes work with both flash and RAM builds
5. Submit a pull request with a clear description

### Testing

Test all examples:

```bash
cd Examples/MPC5744P
for dir in */; do
    if [ -f "$dir/Makefile" ]; then
        echo "Testing $dir..."
        (cd "$dir" && make clean && make && echo "✓ $dir") || echo "✗ $dir"
    fi
done
```

Test with both flash and RAM configurations:

```bash
cd Examples/MPC5744P/Hello_World
make clean && make          # Flash build
make clean && RAM=1 make    # RAM build
```

### Project Structure

```
DEVKIT-Makefile/
├── include.mk              # Main Makefile include
├── common.mk               # Common functions and OS detection
├── MPC5744P.mk            # MPC5744P board configuration
├── MPC5748G/              # MPC5748G board files
├── MPC5744P/              # MPC5744P board files
│   ├── Linker_Files/      # Linker scripts
│   └── Startup_Code/      # Startup assembly files
├── e200_ewl2/             # Embedded Wrapper Library (if included)
└── Examples/              # Example projects
    └── MPC5744P/          # MPC5744P examples
```

## How It Works

### Build Process

1. **Configuration**: Board-specific config (`${MCU}.mk`) sets CPU, flags, linker scripts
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

## License

See [LICENSE](LICENSE) file for details.

Copyright (c) 2017, Jed Frey. All rights reserved.

This project is licensed under the BSD 3-Clause License.

## Acknowledgments

- Inspired by the [Arduino Makefile](https://github.com/sudar/Arduino-Makefile) project
- Uses toolchains from NXP's S32 Design Studio (even though we don't use the IDE itself)
- Example projects from NXP's S32DS SDK
- Built for developers who prefer `make` over clicking through Eclipse dialogs

## Links

- **Repository**: https://github.com/dapperfu/DEVKIT-Makefile
- **S32 Design Studio**: https://www.nxp.com/design/software/development-software/s32-design-studio-ide
  - (Install it, extract the toolchain, then feel free to uninstall it. We won't judge.)
- **MPC5744P Documentation**: https://www.nxp.com/products/processors-and-microcontrollers/power-architecture/mpc57xx-mpc57xxx-mcus/32-bit-mpc574x-family-mcus:MPC574xP
- **MPC5748G Documentation**: https://www.nxp.com/products/processors-and-microcontrollers/power-architecture/mpc57xx-mpc57xxx-mcus/32-bit-mpc574x-family-mcus:MPC574xG
- **OpenSDA Flasher**: https://github.com/dapperfu/opensda_flasher

## Version History

### Recent Changes

- ✅ Fixed source file gathering to handle filenames with spaces
- ✅ Improved toolchain auto-detection with multiple search paths
- ✅ Fixed `asm` keyword usage (changed to `__asm__` for GCC compatibility)
- ✅ Enhanced PATH handling for cross-compilation tools
- ✅ All 19 example projects now build successfully
- ✅ Added dependency file generation (`.d` files) for incremental builds
- ✅ Improved error messages and validation
- ✅ Support for RAM builds via `RAM=1` environment variable

---

## Final Thoughts

This project exists because sometimes the simplest solution is the best one. While NXP provides S32 Design Studio with Eclipse, many developers (especially those used to Linux development workflows) prefer the command line. This Makefile system gives you the power of NXP's toolchain without the overhead of a full IDE.

We're not saying Eclipse is bad. We're just saying that in 2025, we have better options. And sometimes, "better" means a 40-year-old build system that actually works reliably.

Happy building! 🛠️

**Note**: This project requires GNU Make 4.0 or later due to use of the `$(file)` function for efficient argument passing to the compiler. If you're using an older version of Make, you'll need to upgrade. Thankfully, upgrading Make is much easier than upgrading Eclipse.
