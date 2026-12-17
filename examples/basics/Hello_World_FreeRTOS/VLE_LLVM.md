# `-mvle` emits Book E `stwu` into VLE text; the core takes IVOR6 in `memset`

Report for the PowerPC e200 backend of
[dapperfu/llvm-project](https://github.com/dapperfu/llvm-project).
VLE is not in upstream LLVM, so this does not belong on llvm.org.

## Summary

Clang was invoked with `-mvle` and still wrote a Book E function prologue
into a VLE object. On an e200z4251n3 the first store-with-update is decoded
as a 16-bit `se_stb`, and the following halfword is an illegal VLE
instruction. The core takes IVOR6 (program interrupt) inside `memset`,
while FreeRTOS is creating its first task, and the LED tasks never run.

The same application, compiled and linked with the VLE GCC Embedded Warrior
Library, blinks the three colours of the RGB LED at their specified
periods under QEMU. The C that blinks the LEDs is fine. The defect is the
encoding clang put in the VLE text section.

## Environment

- Target: `powerpc-unknown-eabi`, `-mcpu=e200z4251n3`, `-mvle`,
  `-mhard-float`, `-Os`
- Core: e200z4251n3 (VLE only), DEVKIT-MPC5744P
- Compiler that produced the object: clang 24.0.0git
  `524473228142161c99b5f402e6b2a0df4ae5f954` (2026-12-11)
- Compiler under discussion for the remaining hole: clang 24.0.0git
  `d486f3f669839f3e21fc13c6e4ade28e51912485`
- Simulator: `powerpc-vle-qemu` 11.1.92, `-M devkit-mpc5744p`, strict
  lockstep, `-icount shift=4`

The recorded compile line for the library that contains `memset` is:

```
powerpc-unknown-eabi-clang --target=powerpc-unknown-eabi -mcpu=e200z4251n3 \
  -mbig-endian -mvle -mregnames -mhard-float -D__PPC_EABI__=1 \
  -D__PPC_VLE__=1 -Os -g -ffunction-sections -fdata-sections ...
```

`-mvle` is on that line. The object still contains Book E primary opcodes.

## What the core did

Hello_World_FreeRTOS creates three FreeRTOS tasks and then starts the
scheduler. Each task toggles one colour of the RGB LED. `xTaskCreate`
fills the new task block with `memset` before any task runs.

`led_init` does run: at 1.23 ms of virtual time the model reports PC11,
PC12 and PC13 driven high (the LEDs are active low, so they are off).
No later edge occurs. After 4.2 s the three LEDs are still off.

Stopped state, read from the QEMU gdbstub:

| Register | Value | Meaning |
| --- | --- | --- |
| PC | `0x01001060` | `IVOR6_Vector`, the instruction `e_b IVOR6_Vector` |
| SRR0 | `0x01004332` | `memset+6` |
| ESR | `0x08000020` | `ESR_PIL \| ESR_VLEMI` (illegal VLE instruction) |
| LR | `0x01002cca` | `prvCreateTask+0x42` |

`IVOR6_Vector` branches to itself, so the core stays there. `xTaskCreate`
never returns.

ESR bit 36 is `ESR_PIL` and bit 58 is `ESR_VLEMI`
(`llvm/lib/Target/PowerPC` uses the same `PPC_BIT` positions in
`target/ppc/cpu.h` of the e200 QEMU). Together they name an illegal
instruction while the core is in VLE mode.

## The object

`memset` in the Embedded Warrior Library is a call and a return:

```c
void *memset(void *dst, int_t val, size_t n) {
  __fill_mem(dst, val, (uint32_t)n);
  return dst;
}
```

The object is `build/e200_ewl2/llvm/obj/e200z4/fp/c99/memset.o`. Its
`.comment` is only

```
clang version 24.0.0git (git@github.com:dapperfu/llvm-project.git 524473228142161c99b5f402e6b2a0df4ae5f954)
```

That commit has no `llvm/lib/Target/PowerPC/PPCVLEConversion.cpp`. Codegen
emits Book E opcodes, and nothing rewrites them. The whole function is
Book E:

| Address | Bytes | Book E | In a VLE text section |
| --- | --- | --- | --- |
| `+0x00` | `7c 08 02 a6` | `mflr r0` | opcode 31; VLE keeps this encoding |
| `+0x04` | `94 21 ff f0` | `stwu r1, -16(r1)` | opcode 37; not a VLE instruction |
| `+0x08` | `90 01 00 14` | `stw r0, 20(r1)` | opcode 36; the VLE form is `e_stw` |
| `+0x0c` | `93 c1 00 08` | `stw r30, 8(r1)` | opcode 36 |
| `+0x10` | `7c 7e 1b 78` | `mr r30, r3` | opcode 31; VLE keeps this encoding |
| `+0x14` | `48 00 00 01` | `bl __fill_mem` | opcode 18; the VLE form is `e_bl` |
| `+0x18` | `7f c3 f3 78` | `mr r3, r30` | opcode 31 |
| `+0x1c` | `83 c1 00 08` | `lwz r30, 8(r1)` | opcode 32; the VLE form is `e_lwz` |
| `+0x20` | `80 01 00 14` | `lwz r0, 20(r1)` | opcode 32 |
| `+0x24` | `38 21 00 10` | `addi r1, r1, 16` | opcode 14; the VLE form is `e_add16i` |
| `+0x28` | `7c 08 03 a6` | `mtlr r0` | opcode 31; VLE keeps this encoding |
| `+0x2c` | `4e 80 00 20` | `blr` | opcode 19; the VLE form is `se_blr` |

The `bl` immediate is the relocation placeholder. The primary opcode is
what matters.

`e_stwu r1, -16(r1)` is already specified by the assembler test
`llvm/test/MC/PowerPC/vle/vle-32-d-sci8-m-x.s`:

```
# encoding: [0x18,0x21,0x06,0xf0]
e_stwu 1, -16(1)
```

The object has `94 21 ff f0` instead. In VLE, the halfword `94 21` is
`se_stb`. Execution continues at the next halfword, `ff f0`, which has
no VLE decoding. That is `memset+6`, the address in SRR0.

A reduced case is any C function that calls another function, compiled
with the command line above. The prologue is enough to show the defect.
`memset` is the function that faulted in this image.

## What the current tree still does

`d486f3f669839f3e21fc13c6e4ade28e51912485` adds `PPCVLEConversion` in
`PPCPassConfig::addPreEmitPass2`, after the prologue has been inserted.
A 16-byte frame's `STWU` has an 8-bit displacement, so
`convertUpdateForm` rewrites it to `E_STWU`. Rebuilding this `memset`
with that clang would likely fix this one function.

A conversion that does not succeed is silent. The Book E instruction is
left in the function:

```cpp
if (convert(MI)) {
  Changed = true;
  ++NumConverted;
} else {
  LLVM_DEBUG(dbgs() << "  not converted\n");
}
```

`convertUpdateForm` takes that path for a stack update whose base is
`r1` and whose displacement does not fit in 8 bits:

```cpp
if (Disp.isImm() && isInt<8>(Disp.getImm())) {
  MI.setDesc(TII->get(NewOpc));
  return true;
}
if (Base == PPC::R1)
  return false;
```

`llvm/test/CodeGen/PowerPC/vle/vle-conversion.mir` locks that in. It
expects a fitting update to become `E_STWU` and a larger one to stay
Book E:

```
$r1 = STWU $r1, -64, $r1      ; becomes E_STWU
$r1 = STWU $r1, -1040, $r1    ; CHECK: still STWU
```

On a VLE-only e200, `stwu r1, -1040(r1)` is the same illegal encoding
that faulted `memset`. The displacement is larger, so the halfword the
core actually executes is different, and the result is the same class
of program interrupt.

Splitting that update into `e_stw` plus `e_add16i` does not preserve
the Book E rule that `stwu r1` keeps the back chain equal to the stack
pointer. An interrupt between the two instructions would see a stack
pointer that does not match the word it points at. The VLE sequence
has to be one update, or another sequence that keeps that invariant
for the whole prologue.

## Requested change

1. In a function compiled with `-mvle`, every instruction that reaches
   the object file has a VLE encoding. Opcode 31 forms that VLE keeps
   (`mflr`, `mtlr`, `mr`) may stay. Opcode 37 `stwu` may not.
2. When `PPCVLEConversion::convert` returns false, the pass fails the
   compilation. A debug line is not a result.
3. A frame larger than 127 bytes still allocates with a VLE
   store-with-update, including updates of `r1`. The MIR test stops
   expecting a remaining `STWU`.

## Requested tests

CodeGen tests, from C, with `-mvle -mcpu=e200z4251n3 -O2`. MIR coverage
of the pass does not catch a compiler that never runs the pass, which
is how `52447322` shipped this object.

1. A function that calls another function. The prologue
   store-with-update is the bytes `18 21 06 f0`. The halfword `94 21`
   does not appear.
2. A function whose frame is larger than 127 bytes. The object contains
   no Book E `stwu` (primary opcode 37, first byte `0x94` with the
   `stwu` opcode field).
3. `PPCVLEConversion` fails the pass when `convert` returns false, and
   a test feeds it an instruction the converter does not handle.

## How this showed up

The image is the clang build of `examples/basics/Hello_World_FreeRTOS`
in DEVKIT-MPC5744P-Examples. The three tasks in `src/main.c` toggle
PC11, PC12 and PC13 every 1000, 500 and 250 ms. Under
`tests/e200/freertos_leds.py --mode stepped` the clang image produces
no LED period. The GCC image, built with `powerpc-eabivle-gcc` 4.9 and
the GCC EWL, passes: red every 1000 ms, green every 500 ms, blue every
250 ms, each within 50 µs over 4.2 s of virtual time.

That GCC result is the check that the task source and the LED wiring in
the QEMU model are doing what the example specifies. The clang image
stops in `memset` before those tasks exist.
