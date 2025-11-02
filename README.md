# DEVKIT-Makefile

A comprehensive build system for NXP's DEVKIT-MPC57xx development boards, providing a command-line alternative to S32 Design Studio. Modeled after the [Arduino Makefile](https://github.com/sudar/Arduino-Makefile) project, this toolchain enables building embedded projects using GNU Make.

## Features

- ✅ **Cross-compilation support**: PowerPC EABIVLE GCC toolchain integration
- ✅ **Multiple output formats**: Generate ELF, HEX, BIN, and S19 files
- ✅ **Automatic toolchain detection**: Finds installed toolchains automatically
- ✅ **Complete example projects**: 19+ working examples for MPC5744P
- ✅ **Flexible project structure**: Minimal Makefile required per project
- ✅ **Flash programming support**: Integrated with opensda_flasher
- ✅ **Space-aware file handling**: Properly handles filenames with spaces
- ✅ **Clean build system**: Uses GNU Make 4.0+ features for efficient builds

## Supported Boards

- **MPC5744P**: Fully supported with 19 example projects
- **MPC5748G**: Configuration files included (examples in progress)

## Requirements

### Build Tools

- **GNU Make 4.0 or later**: Required for `$(file)` function support
  - Linux: Usually pre-installed (`make --version` to check)
  - Windows: Use [MinGW](https://nuwen.net/mingw.html) or install via package manager
  - macOS: `brew install make` (ensure using GNU make, not BSD make)

- **Bash shell**: Used for better variable expansion
  - Linux/macOS: Usually pre-installed
  - Windows: Included with Git Bash, MinGW, or WSL

### Cross-Compilation Toolchain

You need the PowerPC EABIVLE GCC toolchain. The Makefile will automatically search for it in these locations:

1. `${E200MK_DIR}/powerpc-eabivle-4_9` (project directory)
2. `/usr/local/gcc-4.9.4-vle` (common Linux install location)
3. `/home/jed/Downloads/extract_S32DS_Power_Linux/.../powerpc-eabivle-4_9` (default S32DS path)

**Option 1: Install from S32 Design Studio**

Copy the toolchain from your S32DS installation:

```bash
# Linux
cp -r /path/to/S32DS_Power_v2.1/S32DS/build_tools/powerpc-eabivle-4_9 /usr/local/gcc-4.9.4-vle
cp -r /path/to/S32DS_Power_v2.1/S32DS/build_tools/e200_ewl2 /usr/local/e200_ewl2

# Or symlink to avoid duplication
ln -s /path/to/S32DS_Power_v2.1/S32DS/build_tools/powerpc-eabivle-4_9 /usr/local/gcc-4.9.4-vle
ln -s /path/to/S32DS_Power_v2.1/S32DS/build_tools/e200_ewl2 /usr/local/e200_ewl2
```

**Option 2: Manual Installation**

Extract the toolchain to one of the default paths listed above, or set environment variables:

```bash
export VLE_TOOLCHAIN_DIR=/path/to/powerpc-eabivle-4_9
export VLE_EWL_DIR=/path/to/e200_ewl2
```

### Embedded Wrapper Library (EWL)

The EWL (e200_ewl2) provides standard library functions. It should be located alongside or specified via `VLE_EWL_DIR`.

## Quick Start

### 1. Clone or Download

```bash
git clone https://github.com/dapperfu/DEVKIT-Makefile.git
cd DEVKIT-Makefile
```

### 2. Install Toolchain

See [Cross-Compilation Toolchain](#cross-compilation-toolchain) section above.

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

## Configuration

### Environment Variables

| Variable | Description | Default |
|----------|-------------|---------|
| `VLE_TOOLCHAIN_DIR` | Path to PowerPC GCC toolchain | Auto-detected |
| `VLE_EWL_DIR` | Path to Embedded Wrapper Library | `${E200MK_DIR}/e200_ewl2` |
| `SYSROOT` | System root directory | `${VLE_EWL_DIR}` |
| `SPECS` | Specs file for linker | `ewl_c9x_noio.specs` |
| `WARNINGS` | Warning level | `all` |
| `DEBUG_LVL` | Debug level (1-3) | `3` |
| `C_STD` | C standard | `c99` |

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

include ${E200MK_DIR}/include.mk
```

## Example Projects

The repository includes 19+ working examples for MPC5744P:

| Example | Description |
|---------|-------------|
| `Hello_World` | Basic initialization and GPIO example |
| `Hello_World_PLL` | PLL configuration example |
| `Hello_World_PLL_Interrupt` | Interrupt handling example |
| `ADC_MPC5744P` | Analog-to-Digital Converter |
| `eDMA_MPC5744P` | Enhanced Direct Memory Access |
| `eTimer_MPC5744P` | Enhanced Timer functionality |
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
| `eTimer_Freq_Measurement_MPC5744P` | Timer frequency measurement |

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

**Solution**: The Makefile now handles spaces in filenames, but Make's pattern rules have limitations. Consider renaming files with spaces to use underscores instead.

### Make Version Too Old

**Error**: `$(file) function requires GNU Make 4.0+`

**Solution**: Upgrade GNU Make:
- Linux: Check version with `make --version`, upgrade via package manager
- macOS: `brew install make`
- Windows: Install MinGW with GNU Make 4.0+

## Development

### Contributing

Contributions are welcome! Please:

1. Fork the repository
2. Create a feature branch
3. Test your changes with multiple examples
4. Submit a pull request

### Testing

Test all examples:
```bash
cd Examples/MPC5744P
for dir in */; do
    if [ -f "$dir/Makefile" ]; then
        (cd "$dir" && make clean && make && echo "✓ $dir")
    fi
done
```

## License

See [LICENSE](LICENSE) file for details.

## Acknowledgments

- Inspired by the [Arduino Makefile](https://github.com/sudar/Arduino-Makefile) project
- Uses toolchains from NXP's S32 Design Studio
- Example projects from NXP's S32DS SDK

## Links

- **Repository**: https://github.com/dapperfu/DEVKIT-Makefile
- **S32 Design Studio**: https://www.nxp.com/design/software/development-software/s32-design-studio-ide
- **MPC5744P Documentation**: https://www.nxp.com/products/processors-and-microcontrollers/power-architecture/mpc57xx-mpc57xxx-mcus/32-bit-mpc574x-family-mcus:MPC574xP
- **OpenSDA Flasher**: https://github.com/dapperfu/opensda_flasher

## Version History

### Recent Changes

- ✅ Fixed source file gathering to handle filenames with spaces
- ✅ Improved toolchain auto-detection
- ✅ Fixed `asm` keyword usage (changed to `__asm__` for GCC)
- ✅ Enhanced PATH handling for cross-compilation tools
- ✅ All 19 example projects now build successfully

---

**Note**: This project requires GNU Make 4.0 or later due to use of the `$(file)` function for efficient argument passing to the compiler.