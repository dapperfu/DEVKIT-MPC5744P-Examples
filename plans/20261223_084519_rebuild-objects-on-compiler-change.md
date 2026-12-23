# Rebuild example objects when the compiler changes

## Problem

The working-tree images of `examples/basics/Hello_World` and `examples/analog/ADC_MPC5744P` (built 2026-12-23 03:04 and 03:11) contain Book E functions (`main`, `xcptn_xmpl`, `memory_config_16mhz`, `system160mhz`): they start with `mflr r0; stwu r1` (`7c0802a6 9421ffe0`), which the VLE-only e200z4 cannot run. The objects were compiled 2026-12-16 22:36 with `-mvle`, before the toolchain in `/opt/e200-toolchain` was reinstalled at 23:14. The project rules in `make/include.mk` depend only on the source and its headers, so every later `make` relinked those objects. `make/ewl.mk` already stamps the compiler identity for the EWL library; the project objects do not.

A clean rebuild of both examples gives pure VLE images.

## Design

- In `make/include.mk`, write `${PROJ_DIR}/cc.args` holding the compiler path, `C_FLAGS`, the compiler's version line and a hash of the compiler file, rewritten only when that text changes (same pattern as `EWL_STAMP`).
- Every object rule (`%.o: %.c`, `%.o: %.S`, `${PROJ_DIR}/%.o` forms) depends on it, so a new compiler or new flags recompile every object.
- `make clean` removes it. `*.args` is already ignored.

## Questions (answered with defaults)

1. Stamp per project or per object? Per project; one file.
2. Include C_FLAGS? Yes, a flag change has the same staleness.
3. Hash the compiler (slow)? Yes, one sha256 per make run, as ewl.mk does.
4. GCC builds too? Yes, the rule is toolchain-independent.
5. Commit the rebuilt ELFs? No, these two ELFs are not tracked.
6. Rebuild every example now? No; the stamp makes the next build of each rebuild.
7. Add a Book E scan to the build? Not here; follow-up.
8. File name? `cc.args`, ignored by the existing `*.args` rule.
9. CMake build? Out of scope; it tracks the compiler itself.
10. Verification? `make -q` up to date after a build; changing the stamp text forces recompiles; scan of both rebuilt ELFs shows no Book E function.

## TODOs

- [x] Save this plan to `plans/`
- [ ] Compiler stamp in make/include.mk, objects depend on it
- [ ] Hello_World and ADC_MPC5744P rebuilt and scanned clean
