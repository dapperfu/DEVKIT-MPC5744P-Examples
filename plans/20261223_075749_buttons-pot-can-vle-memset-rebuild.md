# Buttons_Pot_CAN_MPC5744P: rebuild with the VLE EWL memset

## Problem

The committed `Buttons_Pot_CAN_MPC5744P.elf` (043cbdd) links a `memset` in Book E encoding (`7c0802a6 mflr`, `9421fff0 stwu`). The MPC5744P core (e200z4251n3) executes VLE only. On the current QEMU fork (e200-vle-v3, built 2026-12-23 03:15) the image takes IVOR6 (ESR 0x08000020) at `memset+6`, called from `xcp_init`, sends no CAN 0x120 and fails `qemu_test.py`.

The EWL library in `build/e200_ewl2/llvm/lib/e200z4/fp/libc99.a` has since been rebuilt with `-mvle` and `-fno-builtin`; its `memset.o` is VLE. Only the committed image is stale.

## Design

Clean-rebuild the example with the repository's make rules and commit the ELF, HEX and MAP together. No source or make change.

## Questions (answered with defaults)

1. Change `make/ewl.mk`? No, the current library is already VLE.
2. Rebuild other examples' committed ELFs too? No, this plan covers Buttons_Pot_CAN only.
3. Commit `.bin`/`.s19`? No, they are not tracked.
4. Regenerate the A2L? No, it is not tracked since 043cbdd.
5. Toolchain? clang (default), as committed.
6. Verification? `qemu_test.py` on the current QEMU fork, all checks.
7. Update `SIL.md`? No; it records an older run.
8. Add a check that rejects Book E code in a VLE image? Not here; a follow-up.
9. Leave unrelated working-tree changes (Hello_World_FreeRTOS, .cursor/rules)? Yes, untouched.
10. Push? Yes, origin exists.

## TODOs

- [x] Save this plan to `plans/`
- [ ] Rebuild and commit ELF, HEX, MAP; qemu_test.py passes
