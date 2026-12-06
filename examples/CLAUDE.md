# Examples

These rules apply to the projects under `examples/`. They add to the rules in the repository's top-level `CLAUDE.md`.

## XCP-enabled projects

An XCP-enabled project is an example that links an XCP server, such as the ones whose Makefile has an `a2l` target.

A person with a new board SHALL be able to program it and connect a calibration tool to it before setting up a compiler. The repository therefore carries the built files of every XCP-enabled project.

### Required files

Every XCP-enabled project SHALL have an A2L file, `<Project>.a2l`, written by its build (`make a2l`, which runs `xcp-a2l`).

Every XCP-enabled project SHALL have these four files committed in its directory:

- `<Project>.a2l`: the measurements, characteristics and events, with their addresses
- `<Project>.elf`: the program with its symbols
- `<Project>.map`: the linker map of that program
- `<Project>.hex`: the image to program

SHALL NOT commit a `.bin` or `.s19` file. The HEX file is the committed flash image; a build writes the other two.

A project that is not XCP-enabled SHALL have none of its built files committed.

### One build

The four files SHALL come from one build with the default toolchain and default variables (`make` in the project directory, then `make a2l`). The addresses in the A2L file SHALL be the addresses in the committed ELF, MAP and HEX.

The four files SHALL be committed together in one commit. This is a tightly coupled set under Exception 1b of the atomic commit rules.

A change that alters the image of an XCP-enabled project (its sources, its linker script, the build system, the EWL or the default toolchain) SHALL rebuild the four files and commit them in the same change.

SHALL NOT commit an A2L file generated from a build other than the one that produced the committed ELF, MAP and HEX.

### Ignored file types

`.gitignore` ignores `*.elf`, `*.map`, `*.hex`, `*.a2l`, `*.bin` and `*.s19` for every project. Add the four files of an XCP-enabled project with `git add -f`.

### When `xcp-a2l` is missing

Without `xcp-a2l` the A2L file cannot be written. SHALL NOT commit a rebuilt ELF, MAP or HEX of an XCP-enabled project without its A2L file. Say that `xcp-a2l` is missing and leave the four committed files as they are.
