# Contributing

## Who is behind this

This project has one developer: a controls engineer who is currently a stay-at-home dad. The only hardware available to it is a single DEVKIT-MPC5744P, a board that costs about $100.

That sets the limits of what has been tested:

- **One board.** Everything that has run on hardware has run on a DEVKIT-MPC5744P.
- **One reference compiler.** The LLVM toolchain is compared against NXP's free `powerpc-eabivle` GCC 4.9. There is no Wind River Diab licence and no Green Hills licence here.
- **Only this repository's code.** The examples in [`examples/`](examples), in C and in Rust ([`examples/rust/`](examples/rust/README.md), built on the crates in [`rust/`](rust/README.md)), are small. No production code base has been built with the toolchain.

You very likely have what this project lacks: a real code base, a commercial compiler, or a different board. That is where help counts most.

## The biggest contribution: build your existing code

Take a code base you already build for an e200 part and build it with the LLVM toolchain ([docs/BUILDING.md](docs/BUILDING.md#llvm) says how to get one). It does not matter which compiler the code is built with today:

- **GCC** (`powerpc-eabivle-gcc` from S32 Design Studio, or another GCC fork)
- **Wind River Diab**
- **Green Hills MULTI**

Useful results, from least to most effort:

1. **Does it compile?** Report the source constructs, pragmas, attributes, inline assembly and command-line options that clang rejects or ignores.
2. **Does it link?** Report linker script features, section placement and library problems with `ld.lld`.
3. **Does it run?** Report any difference in behaviour between the image from your compiler and the image from LLVM.
4. **How does it compare?** Code size and execution time against your compiler, with the options used for each.

A failure is as useful as a pass. So is "it built and ran with no changes", because nobody has been able to say that about a real code base yet.

You do not need to share proprietary code. The smallest piece of source that shows the problem, or only the compiler's error output and the command line, is enough to work from.

## Test on your own boards

Run the examples and the toolchain on hardware you have:

- **Another DEVKIT-MPC5744P.** Confirms the results are not particular to one board.
- **Other MPC5744P hardware.** Custom boards, or NXP's evaluation boards for the same part.
- **Other e200 parts.** MPC56xx, MPC57xx and SPC5 devices.

Support for anything beyond the MPC5744P was written from the reference manuals and has never run on silicon. A test on another part shows whether the reference documentation was implemented correctly: core features, instruction encodings, register addresses, startup code and linker memory maps. A wrong bit in a register definition is found in minutes on a board and may never be found from a datasheet.

## Reporting

Open an issue in this repository with:

- The part number and the board
- The compiler you compared against and its version
- The LLVM commit, and the commit of this repository
- The command line and the complete output
- What you expected and what happened

For a difference in behaviour at run time, the two ELF files, or the disassembly of the function that differs, save the most time.

## Other contributions

- New examples, or fixes to the existing ones
- Board files (startup code, linker scripts, `make/<MCU>.mk` and `cmake/<MCU>.cmake`) for another part
- Corrections to the documentation

Before sending a pull request, build the examples with both toolchains and check the images:

```bash
LLVM_TOOLCHAIN_DIR=/path/to/llvm tests/toolchain_matrix.py
```

If you have only one of the two toolchains, say which one in the pull request.
