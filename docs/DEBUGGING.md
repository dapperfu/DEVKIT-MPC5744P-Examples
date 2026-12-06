# Lab: Debugging the DEVKIT-MPC5744P with OpenSDA and LLDB

A hands-on lab in the style of a microcontrollers course (for example
Purdue ME 568). It assumes you can open a terminal, change directories and
run `make`. It assumes nothing about debuggers, compilers or the inside of
the chip: each idea is explained the first time it is used.

By the end you will have stopped a running microcontroller, read and
changed its memory and hardware registers, walked through its code one
line at a time, turned LEDs on by hand, and measured the timing of a
program to better than one percent, with nothing but the USB cable that
came with the board.

Every command in this lab was run on a DEVKIT-MPC5744P. The outputs shown
are copied from those runs; your numbers will differ a little where they
depend on timing.

## Contents

1. [Objectives](#1-objectives)
2. [Equipment and software](#2-equipment-and-software)
3. [Background: what a debugger is and how this one reaches the chip](#3-background)
4. [Part A: Build and flash the program](#part-a-build-and-flash-the-program)
5. [Part B: Start the debug server](#part-b-start-the-debug-server)
6. [Part C: Connect LLDB](#part-c-connect-lldb)
7. [Part D: Breakpoints](#part-d-breakpoints)
8. [Part E: Looking around: variables, registers, memory](#part-e-looking-around)
9. [Part F: Stepping through code](#part-f-stepping-through-code)
10. [Part G: Changing the hardware by hand](#part-g-changing-the-hardware-by-hand)
11. [Part H: Run, stop, and measure time](#part-h-run-stop-and-measure-time)
12. [Part I: Ending a session](#part-i-ending-a-session)
13. [Part J: The Rust version, and optimised code](#part-j-the-rust-version-and-optimised-code)
14. [Part K: Proving the timing with the debugger (worked results)](#part-k-proving-the-timing-with-the-debugger)
15. [Lab report questions](#lab-report-questions)
16. [Appendix 1: LLDB command summary](#appendix-1-lldb-command-summary)
17. [Appendix 2: Using GDB instead](#appendix-2-using-gdb-instead)
18. [Appendix 3: Troubleshooting](#appendix-3-troubleshooting)

---

## 1. Objectives

After this lab you can:

- explain what the ELF and HEX files are and which one the debugger needs;
- program (flash) the board from the command line;
- connect a debugger to the running board through OpenSDA;
- stop the program at a chosen line (a **breakpoint**) and continue it;
- read program variables, CPU registers and peripheral registers;
- step through the code line by line and instruction by instruction;
- write to a peripheral register to drive an output by hand;
- measure the real timing of a program and check it against the design.

## 2. Equipment and software

| Item | What it is for |
| --- | --- |
| DEVKIT-MPC5744P board | The target: an NXP MPC5744P microcontroller (e200z4 core) with an RGB LED |
| Micro-USB cable | Power, programming and debugging all go over this one cable |
| A Linux PC with this repository | Where you build and run the debugger |
| `/opt/e200-toolchain` | The compiler (clang) and the `opensda` flash and debug programs ([docs/BUILDING.md](BUILDING.md#toolchains)) |
| The e200 LLVM build | Supplies `lldb`, the debugger; it is in the `bin/` directory of the LLVM build of the toolchain, next to its `clang` |

Tell your terminal where LLDB is, once per terminal. Replace the path with
the one on your PC:

```bash
export LLDB=/path/to/llvm-project/build-e200/bin/lldb
```

Check that the pieces are there:

```bash
ls /opt/e200-toolchain/bin/opensda /opt/e200-toolchain/bin/opensda-server
```

```bash
$LLDB --version
```

The second command prints a line that starts with `lldb version`.

All commands below are run from the top directory of this repository
unless the step says otherwise.

## 3. Background

### 3.1 What a debugger does

Normally a microcontroller runs its program and you only see the outside:
an LED blinks, or it does not. A **debugger** lets you look inside while
it runs. It can:

- **halt** the processor at any moment, freezing the program in place;
- **read** anything in memory or in a register while it is halted;
- **write** new values into memory and registers;
- **resume** the program, or run it one line or one instruction at a time;
- **stop automatically** when the program reaches a chosen line: a
  **breakpoint**.

Think of it as an oscilloscope for software: instead of probing a voltage
on a pin, you probe a variable in the code.

### 3.2 How the pieces connect

```
 Your PC                                             The board
+-----------------+   TCP port 7224   +----------------+   USB   +----------+  JTAG   +----------+
| lldb            | <---------------> | opensda-server | <-----> | OpenSDA  | <-----> | MPC5744P |
| (the debugger:  |   "GDB remote     | (talks to the  |         | chip     |         | e200z4   |
|  you type here) |    protocol"      |  probe)        |         | (probe)  |         | core     |
+-----------------+                   +----------------+         +----------+         +----------+
```

- The **OpenSDA** chip on the board is a small debug probe built into the
  board. Over USB it takes orders from the PC; over **JTAG** (a 4-wire
  test port that every MPC5744P has) it controls the main chip.
- **`opensda-server`** is a program on your PC that drives the probe. It
  speaks the "GDB remote protocol" on a network port (7224), which is
  the standard language debuggers use to talk to targets.
- **`lldb`** is the debugger you type into. It is part of the LLVM
  project, the same project as the `clang` compiler that builds the code.

### 3.3 The files the build makes

| File | What it is | Who uses it |
| --- | --- | --- |
| `<Project>.hex` | The program as bytes and addresses, nothing else | The flasher writes it into the chip's flash memory |
| `<Project>.elf` | The same program **plus** the names of every function and variable, and which source line each instruction came from (the **debug information**) | The debugger: this is how it can say "line 61 of main.c" instead of "address 0x010041e2" |
| `<Project>.map` | A text listing of where the linker put everything | You, when you want to find an address by hand |

The chip only ever holds the bytes. The ELF stays on the PC and gives the
debugger the names.

### 3.4 The program used in this lab

The C example [`examples/basics/Hello_World_FreeRTOS`](../examples/basics/Hello_World_FreeRTOS/src/main.c)
blinks the three colours of the RGB LED, each from its own **task** under
the FreeRTOS real-time operating system:

| Task | LED | Pin | Blinks at | Changes every | Source line that changes it |
| --- | --- | --- | --- | --- | --- |
| `red_task` | red | PC11 | 0.5 Hz | 1000 ms | `main.c:61` |
| `green_task` | green | PC12 | 1 Hz | 500 ms | `main.c:72` |
| `blue_task` | blue | PC13 | 2 Hz | 250 ms | `main.c:83` |

Each task is an endless loop: flip its LED, then `vTaskDelay()` for its
time. FreeRTOS counts time in **ticks**; here one tick is 1 ms, kept in the
variable `xTickCount`. That variable will be our stopwatch.

The LEDs are **active low**: writing 0 to a pin turns its LED **on**.

---

## Part A: Build and flash the program

**Flashing** means writing the program into the chip's flash memory, where
it stays after power is removed. The `flash` target builds the program if
needed, then programs and verifies it:

```bash
make -C examples/basics/Hello_World_FreeRTOS flash
```

The end of the output looks like this:

```
Image Hello_World_FreeRTOS.hex: 9922 bytes in 5 segment(s), 0x00FA0000..0x010043BC
Starting /opt/e200-toolchain/bin/opensda-server -startserver -singlesession -serverport=7224 -interface=OPENSDA -device=MPC5744P
Sending      100%  9.7 KiB in 0.0s (9216.5 KiB/s)
Programming  done in 12.1s
Verifying    100%  9.7 KiB in 0.4s (26.4 KiB/s, read back)
Command Executed successfully: reset
Reset target (monitor reset)
Done.
```

- `Programming` erased the whole code flash and wrote the new program.
- `Verifying ... read back` read the flash back and compared it.
- `reset` restarted the chip, so the program is now running.

**Check:** the RGB LED is blinking: red slowly, green faster, blue fastest.

Programming erases everything else in the code flash. Only one program
lives on the chip at a time.

## Part B: Start the debug server

The debugger needs `opensda-server` running. Open a **second terminal**
(keep it visible) and start it:

```bash
/opt/e200-toolchain/bin/opensda-server -startserver -singlesession -device=MPC5744P -interface=OPENSDA -port=USB1 -serverport=7224
```

Wait for the last line:

```
All Servers Running
```

| Option | Meaning |
| --- | --- |
| `-startserver` | Start serving at once |
| `-singlesession` | Exit when the debugger disconnects (start it again for the next session) |
| `-device=MPC5744P` | Which chip is on the board |
| `-interface=OPENSDA -port=USB1` | Use the OpenSDA probe on the first USB board |
| `-serverport=7224` | The network port LLDB connects to |

Only one program can use the probe at a time. Do not run `make flash`
while the server is running.

## Part C: Connect LLDB

In your **first terminal**, go to the project directory and start LLDB with
the ELF file:

```bash
cd examples/basics/Hello_World_FreeRTOS
```

```bash
$LLDB Hello_World_FreeRTOS.elf
```

LLDB prints a `(lldb)` prompt. From here on, commands in grey boxes marked
`lldb` are typed at that prompt, not in the shell. Connect to the server:

```lldb
gdb-remote 7224
```

```
Process 1 stopped
* thread #1, stop reason = signal SIGTRAP
    frame #0: 0x01000000 Hello_World_FreeRTOS.elf`_start at startup.S:40
-> 40  			e_lis	%r4, 0xFC05
```

What happened:

- The server **reset** the chip when LLDB connected, and halted it on its
  very first instruction, at address `0x01000000`.
- That instruction is in the start-up code, `startup.S`, line 40, which
  runs before `main()`. (The LEDs stop blinking: the chip is halted.)
- `SIGTRAP` is simply the debugger's word for "the target stopped".

## Part D: Breakpoints

A **breakpoint** tells the chip: "when you are about to execute this
instruction, halt". Set one on the line of `main.c` that flips the red LED:

```lldb
breakpoint set -f main.c -l 61 -H
```

```
Breakpoint 1: where = Hello_World_FreeRTOS.elf`red_task + 14 at main.c:61:35, address = 0x010041e2
```

- `-f main.c -l 61`: file and line.
- `-H`: a **hardware** breakpoint. The program is in flash memory, which the
  debugger cannot quickly rewrite, so instead of patching the code it loads
  the address into a comparator inside the core (the e200 has a few). Always
  use `-H` on this board.
- LLDB looked up which instruction line 61 starts at, `0x010041e2`, 14
  bytes into the function `red_task`, and put the breakpoint there.

### D.1 Check where a breakpoint really landed

A debugger turns "line 61" into an address using a table the compiler
writes into the ELF file. Always check that address against the real
instructions. In a **third terminal**, in the project directory, list the
instructions of `red_task` with the source line of each group:

```bash
cd examples/basics/Hello_World_FreeRTOS
```

```bash
/opt/e200-toolchain/bin/powerpc-unknown-eabi-llvm-objdump -d -l --mattr=+vle --disassemble-symbols=red_task Hello_World_FreeRTOS.elf
```

```
010041d4 <red_task>:
; main.c:57
 10041d4: 00 80        	se_mflr 0
 10041d6: 18 21 06 f0  	e_stwu 1, -16(1)
 10041da: d3 f1        	se_stw 31, 12(1)
 10041dc: d5 01        	se_stw 0, 20(1)
 10041de: 01 1f        	se_mr 31, 1
 10041e0: d2 3f        	se_stw 3, 8(31)
; main.c:61
 10041e2: 70 9f e7 fc  	e_lis 4, 65532
 10041e6: 30 64 13 2b  	e_lbz 3, 4907(4)
 10041ea: 18 63 e0 01  	e_xori 3, 3, 1
 10041ee: 34 64 13 2b  	e_stb 3, 4907(4)
; main.c:62
 10041f2: 70 60 03 e8  	e_li 3, 1000
 10041f6: 79 ff ef 47  	e_bl 0x100313c <vTaskDelay>
; main.c:60
 10041fa: e8 f4        	se_b 0x10041e2 <red_task+0xe>
```

How to read it: each line is one machine instruction, with its address,
its bytes, and its name (`e_lbz` loads a byte, `e_xori` flips a bit,
`e_stb` stores a byte, `e_bl` calls a function, `se_b` jumps). The first
six instructions are the function's **prologue**, which sets up its stack
frame once. The last instruction, `se_b 0x10041e2`, is the `for (;;)` of
line 60: it jumps back to the top of the loop.

The breakpoint is right: `0x010041e2` is the first instruction of line 61
and the place `se_b` jumps back to, so it is hit on every pass of the loop.
A breakpoint one instruction earlier, at `0x010041e0` in the prologue,
would stop the program once and never again.

This is worth checking because it has gone wrong before. An earlier build
of this toolchain wrote every line's address **2 bytes too early**: line 61
landed on the prologue's `se_stw` at `0x010041e0`, and line 62 landed in the
middle of the 4-byte `e_stb`, where no instruction starts, so that
breakpoint never fired. The fix is LLVM commit `0708574d9669` in the
toolchain in `/opt/e200-toolchain`. If your listing shows `; main.c:61`
above `0x010041e0`, your toolchain predates the fix: break on the address
instead, with `breakpoint set -a 0x010041e2 -H`. The addresses change when
the code or the compiler changes, so look them up again after a rebuild.

Two lessons for any debugger and any compiler:

- **A breakpoint that never fires does not prove the code never runs.**
  Check where the breakpoint landed before you believe it.
- **The machine code is the truth;** the source lines are the compiler's
  description of it, and that description can be wrong.

### D.2 Breakpoints on functions, listing and deleting

You can break on a function by its name. A useful one here is
`vTaskDelay`, the FreeRTOS function every task calls to wait:

```lldb
breakpoint set -n vTaskDelay -H
```

```
Breakpoint 2: where = Hello_World_FreeRTOS.elf`vTaskDelay + 16 at tasks.c:2460:20, address = 0x0100314c
```

(For a function name, LLDB puts the breakpoint after the prologue, inside
the function body, which runs on every call.) Part H uses it. For now, list the breakpoints and delete this
one:

```lldb
breakpoint list
```

```lldb
breakpoint delete 2
```

### D.3 Run to the breakpoint

Now let the program run until it reaches the breakpoint:

```lldb
process continue
```

```
Process 1 resuming
Process 1 stopped
* thread #1, stop reason = breakpoint 1.1
    frame #0: 0x010041e2 Hello_World_FreeRTOS.elf`red_task(arg=0x00000000) at main.c:61:35
   58  	    (void)arg;    /* not used */
   59
   60  	    for (;;) {
-> 61  	        SIUL2.GPDO[LED_RED_PIN].R ^= 1;             /* change the LED */
   62  	        vTaskDelay(pdMS_TO_TICKS(RED_DELAY_MS));    /* wait */
   63  	    }
```

The arrow `->` marks the line about to run. The program ran the start-up
code, `main()`, created the tasks, started FreeRTOS, and halted in
`red_task` just **before** the red LED is flipped.

## Part E: Looking around

The chip is halted; nothing changes until you resume it. Look at it.

**Where am I, and how did I get here?** (`bt` is "backtrace", the chain of
function calls)

```lldb
bt
```

```
* thread #1, stop reason = breakpoint 1.1
  * frame #0: 0x010041e2 Hello_World_FreeRTOS.elf`red_task(arg=0x00000000) at main.c:61:35
```

**Local variables of this function:**

```lldb
frame variable
```

```
(void *) arg = 0x00000000
```

**Global variables**, here FreeRTOS's millisecond counter:

```lldb
target variable xTickCount
```

```
(volatile TickType_t) xTickCount = 0
```

It is 0: this is the very first pass through the task, at time zero.

**Expressions** in C, for example the name of the task that is running:

```lldb
expression pxCurrentTCB->pcTaskName
```

```
(char[12]) $0 = "red"
```

**CPU registers:** `pc` is the program counter (the address of the next
instruction), `lr` the link register (where a function returns to), `r1`
the stack pointer:

```lldb
register read pc lr r1
```

```
  pc = 0x010041e2  Hello_World_FreeRTOS.elf`red_task + 14 at main.c:61:35
  lr = 0x01003e48  Hello_World_FreeRTOS.elf`prvTaskExitError at port.c:53
  r1 = 0x400008e0  Hello_World_FreeRTOS.elf`ucHeap + 2016
```

`r1` points into `ucHeap`: FreeRTOS gave each task its own stack out of its
heap.

**Peripheral registers.** Every peripheral of the chip is a set of
registers at fixed addresses (the "memory map" of the reference manual).
The output latch of a pin is one byte, `SIUL2.GPDO[pin]`:

```
address = 0xFFFC0000 (SIUL2 base) + 0x1300 (GPDO) + pin number
PC11 is pin 43 = 0x2B   ->  red   at 0xFFFC132B
PC12 is pin 44 = 0x2C   ->  green at 0xFFFC132C
PC13 is pin 45 = 0x2D   ->  blue  at 0xFFFC132D
```

Read the three LED latches, one byte each (`-s1`), in hex (`-fx`):

```lldb
memory read -s1 -fx -c3 0xFFFC132B
```

```
0xfffc132b: 0x01 0x01 0x00
```

Red and green are 1: off (active low). Blue is 0: **on**, already. The
three tasks have the same priority, and FreeRTOS started the one created
last, `blue_task`, first: it has flipped its LED once and is waiting. Red
is about to have its turn. (Look at the board: only blue is lit.)

Why not `expression SIUL2.GPDO[43].R`? `SIUL2` is a C **macro**, and the
debug information holds variables and types, not macros. Use the address,
or cast it:

```lldb
expression *(volatile unsigned char *)0xFFFC132B
```

## Part F: Stepping through code

There are four ways to step. Do them in this order.

**1. Step over** runs the rest of the current line, and any function it
calls, without stopping inside them, and stops at the next line:

```lldb
thread step-over
```

```
* thread #1, stop reason = step over
    frame #0: 0x010041f2 Hello_World_FreeRTOS.elf`red_task(arg=0x00000000) at main.c:62:9
-> 62  	        vTaskDelay(pdMS_TO_TICKS(RED_DELAY_MS));    /* wait */
```

Line 61 ran and flipped the red LED, so read the latches again:

```lldb
memory read -s1 -fx -c3 0xFFFC132B
```

```
0xfffc132b: 0x00 0x01 0x00
```

Red is now 0: **on**. Look at the board.

**2. Step in** runs to the next line, and if the current line calls a
function, stops on the first line **inside** it. Line 62 calls `vTaskDelay`:

```lldb
thread step-in
```

```
* thread #1, stop reason = step in
    frame #0: 0x0100314c Hello_World_FreeRTOS.elf`vTaskDelay(xTicksToDelay=1000) at tasks.c:2460:20
-> 2460	        BaseType_t xAlreadyYielded = pdFALSE;
```

You are now inside FreeRTOS itself, and the debugger shows the argument,
`xTicksToDelay=1000`, the 1000 ms of `RED_DELAY_MS`.

**3. Step out** finishes the current function and stops in its caller:

```lldb
thread step-out
```

```
* thread #1, stop reason = step out
    frame #0: 0x010041fa Hello_World_FreeRTOS.elf`red_task(arg=0x00000000) at main.c:60:5
-> 60  	    for (;;) {
```

`vTaskDelay(1000)` let the other tasks run for one second, then returned.
LLDB stops just after the call, on the `se_b` that the listing of D.1 gives
to line 60, the `for (;;)`.

**4. Step one machine instruction:**

```lldb
thread step-inst
```

```
* thread #1, stop reason = breakpoint 1.1
    frame #0: 0x010041e2 Hello_World_FreeRTOS.elf`red_task(arg=0x00000000) at main.c:61:35
```

The `se_b` jumped back to the top of the loop, onto your breakpoint, so
LLDB names that as the reason. Do it once more:

```lldb
thread step-inst
```

```
* thread #1, stop reason = instruction step into
    frame #0: 0x010041e6 Hello_World_FreeRTOS.elf`red_task(arg=0x00000000) at main.c:61:35
```

`pc` went from `0x010041e2` to `0x010041e6`: compare with the listing of
D.1, `e_lis` then `e_lbz`. One C
line is usually several instructions, and `pc` moves by 2 or 4 bytes per
step: the MPC5744P runs **VLE** code, a mix of 16-bit and 32-bit
instructions.

Keep the `llvm-objdump` listing of D.1 open while you step: it shows the
instruction at every `pc`. Do not use LLDB's own `disassemble` command on
this chip: it does not know VLE and prints wrong instructions.

## Part G: Changing the hardware by hand

A debugger can **write** as well as read. Turn the green LED on by writing
0 into its latch:

```lldb
memory write -s1 0xFFFC132C 0
```

```lldb
memory read -s1 -fx -c3 0xFFFC132B
```

```
0xfffc132b: 0x00 0x00 0x01
```

(Red is still on from Part F, and blue has flipped off since Part E.)
The green LED lights at once, with the program still halted: you drove a
pin from your keyboard. This is how you check wiring and hardware before
the software that drives it is finished. Write 1 to turn it off again:

```lldb
memory write -s1 0xFFFC132C 1
```

Be careful what you write: a wrong value in the wrong register can stop a
clock or switch off a peripheral. A reset (Part I) undoes everything.

## Part H: Run, stop, and measure time

### H.1 Stop at every pass of the loop

The breakpoint at the top of the red loop is still set. Continue, and read
the stopwatch at each stop:

```lldb
process continue
```

```lldb
target variable xTickCount
```

```lldb
memory read -s1 -fx -c3 0xFFFC132B
```

Repeat these three commands five times. One run, after Parts D to G (the
step-out of Part F used up the first second):

| Stop | `xTickCount` | Red latch |
| --- | --- | --- |
| 1 | 2000 | `0x01` off |
| 2 | 3000 | `0x00` on |
| 3 | 4000 | `0x01` off |
| 4 | 5000 | `0x00` on |
| 5 | 6000 | `0x01` off |

The red task comes round exactly every 1000 ticks, and the LED alternates:
the program does what the design says. (The stop is before line 61 runs,
so the latch shows the state from the previous pass.)

### H.2 Watch FreeRTOS switch between tasks

Switch the loop breakpoint off, so only the new one stops the program,
and put a breakpoint on `vTaskDelay`, which every task calls to wait:

```lldb
breakpoint disable 1
```

```lldb
breakpoint set -n vTaskDelay -H
```

Continue a few times, and at each stop ask who called and for how long:

```lldb
process continue
```

```lldb
p pxCurrentTCB->pcTaskName
```

```lldb
frame variable
```

```lldb
target variable xTickCount
```

One run, starting at tick 5000:

| Stop | Task | `xTicksToDelay` | `xTickCount` |
| --- | --- | --- | --- |
| 1 | red | 1000 | 5000 |
| 2 | green | 500 | 5000 |
| 3 | blue | 250 | 5000 |
| 4 | blue | 250 | 5250 |

At tick 5000 all three tasks were due together, and the scheduler ran them
one after the other, each flipping its LED and asking to wait its own
time. Next due was blue alone, 250 ticks later. This is the scheduler of
a real-time operating system, seen from the inside.

### H.3 Run freely, stop with Ctrl+C

Now let the program run freely and stop it from the keyboard. First switch
the `vTaskDelay` breakpoint off too (it is number 3: `breakpoint list`
shows the numbers), so nothing stops the program:

```lldb
breakpoint disable 3
```

```lldb
process continue
```

The LEDs blink again. Wait a few seconds, then press **Ctrl+C** in the LLDB
terminal. The chip halts wherever it is:

```
* thread #1, stop reason = signal SIGINT
    frame #0: 0x010037f2 Hello_World_FreeRTOS.elf`prvIdleTask(pvParameters=0x00000000) at tasks.c:5826:9
```

It stopped in `prvIdleTask`, the FreeRTOS **idle task**, which runs when
all three LED tasks are waiting. That is where the chip spends nearly all
its time: a blink takes microseconds, the waits take hundreds of
milliseconds.

Read the stopwatch and the LEDs:

```lldb
target variable xTickCount
```

```lldb
memory read -s1 -fx -c3 0xFFFC132B
```

Repeat `process continue`, wait, Ctrl+C, and the two reads a few times,
and write each result in a table. One run on the lab board, with nothing
else done in the session, stopped about 3 s apart:

| Stop | `xTickCount` | Red | Green | Blue |
| --- | --- | --- | --- | --- |
| 1 | 2974 | `0x00` on | `0x01` off | `0x01` off |
| 2 | 5974 | `0x01` off | `0x01` off | `0x01` off |
| 3 | 8973 | `0x00` on | `0x01` off | `0x01` off |

**Predict the LEDs from the time.** Every LED starts off and flips at tick
0, then once every period. After `n` flips it is on if `n` is odd.

- Red at 2974 ms: flips at 0, 1000, 2000: 3 flips, odd: **on**. Matches.
- Green at 2974 ms: flips at 0, 500, ..., 2500: 6 flips, even: **off**.
  Matches.
- Blue at 2974 ms: flips at 0, 250, ..., 2750: 12 flips, even: **off**.
  Matches.

Check the other two rows yourself. When the prediction fails, either the
timing is wrong or your understanding of the code is: both are worth
finding. The rule holds after Parts D to G too: there the program flipped
the LEDs itself while you stepped, at the same ticks. One such run
stopped at 4999 (red on, green and blue off) and 7998 (all off): count the
flips and check.

FreeRTOS stops its tick timer while the debugger halts the core (the PIT
is set to freeze in debug mode), so `xTickCount` counts only the time the
program really ran.

The stopwatch also checks the clock. Between stops 1 and 2 the PC waited
3 s and `xTickCount` advanced 3000. If the tick were not 1 ms, for
example because the system clock was set up wrong, this difference would
show it.

## Part I: Ending a session

Let the program run on and disconnect:

```lldb
process detach
```

```lldb
quit
```

`-singlesession` makes the server exit too. Start it again (Part B) for
the next session; connecting resets the chip, so every session starts from
the first instruction.

## Part J: The Rust version, and optimised code

[`examples/rust/devkit-mpc5744p/examples/rgb_led_blink.rs`](../examples/rust/devkit-mpc5744p/examples/rgb_led_blink.rs)
blinks the same LEDs with the same timings in Rust. It has no RTOS: each
LED has one channel of the **periodic interrupt timer** (PIT), a hardware
down-counter that sets a flag every 1000, 500 or 250 ms, and the main
loop polls the three flags.

Build and flash it (quit LLDB and stop the server first):

```bash
make -C examples/rust flash EXAMPLE=rgb_led_blink
```

Start the server (Part B), then connect from `examples/rust`:

```bash
cd examples/rust
```

```bash
$LLDB out/rgb_led_blink.elf
```

```lldb
gdb-remote 7224
```

The Rust build is **optimised**: the compiler merged small functions into
their callers (**inlining**) and rearranged the code. That changes how you
debug it:

- A breakpoint on a source line inside the loop, such as `-l 93`, finds
  **no location**: after inlining, no instruction "starts" that line.
- A breakpoint on a function that was inlined lands on **every copy**:

  ```lldb
  breakpoint set -n has_expired -H
  ```

  ```
  Breakpoint 1: 3 locations.
  ```

  `has_expired` (read a PIT flag) was copied into the loop three times,
  once per LED.
- So break on **addresses** instead. Find them with `llvm-objdump` and its
  source lines, in a shell:

  ```bash
  /opt/e200-toolchain/bin/powerpc-unknown-eabi-llvm-objdump -d -l --mattr=+vle out/rgb_led_blink.elf | less
  ```

  In this build the main loop starts at `0x010032ae`, and the stores that
  flip the LEDs are at `0x010032c0` (red), `0x010032d4` (green) and
  `0x010032e8` (blue). The addresses change whenever the code or the
  compiler changes: look them up again after every rebuild.

  ```lldb
  breakpoint set -a 0x010032c0 -H
  ```

  `image lookup -a <address>` tells you which source line an address came
  from, inlined functions included.

In unoptimised code (the C build of this lab), every line has its own
instructions and every variable is in memory, which is why C debugging
felt easier. That is the usual trade-off: optimised code is smaller and
faster, unoptimised code is easier to debug.

## Part K: Proving the timing with the debugger

This is how the Rust program was checked on the board after it was
written: not by watching the LEDs, but by measuring them through the
debugger. Everything below is a real run. It was done first with GDB
(Appendix 2) and repeated with LLDB.

### K.1 The setup is right: read the registers

Run to the main loop, so the program has finished its set-up:

```lldb
breakpoint set -a 0x010032ae -H
```

```lldb
process continue
```

```lldb
breakpoint delete 1
```

Read the clock status and the PIT:

```lldb
memory read -s4 -fx -c1 0xFFFB8000
```

```lldb
memory read -s4 -fx -c1 0xFFF84000
```

```lldb
memory read -s4 -fx -c4 0xFFF84100
```

```lldb
memory read -s4 -fx -c4 0xFFF84110
```

```lldb
memory read -s4 -fx -c4 0xFFF84120
```

| Register | Address | Read | What it means |
| --- | --- | --- | --- |
| `MC_ME.GS` | `0xFFFB8000` | `0x30130072` | Mode DRUN (top 4 bits `3`), system clock = PLL0 (bottom 4 bits `2`): the chip runs at 160 MHz |
| `PIT_0.MCR` | `0xFFF84000` | `0x00000000` | PIT on, keeps counting while the debugger halts the core |
| Channel 0 `LDVAL` | `0xFFF84100` | `0x026259FF` = 39 999 999 | red: 40 000 000 clocks = 1000 ms at 40 MHz |
| Channel 1 `LDVAL` | `0xFFF84110` | `0x01312CFF` = 19 999 999 | green: 500 ms |
| Channel 2 `LDVAL` | `0xFFF84120` | `0x0098967F` = 9 999 999 | blue: 250 ms |
| `TCTRL` of each | `+0x08` | `0x00000001` | timer running, no interrupt |

A PIT channel counts down from `LDVAL` to 0, so its period is `LDVAL + 1`
clocks. The PIT clock is the 160 MHz system clock divided by 4: 40 MHz.
So the program's settings are right **if** the PIT really runs at 40 MHz.

### K.2 The timing is right: measure it

To measure time inside the chip, borrow the PIT's unused fourth channel
(channel 3) as a stopwatch: load it with the largest value and start it.
It then counts down at 40 MHz for 107 s:

```lldb
memory write -s4 0xFFF84138 0
```

```lldb
memory write -s4 0xFFF84130 0xFFFFFFFF
```

```lldb
memory write -s4 0xFFF84138 1
```

(`0xFFF84130` is channel 3's `LDVAL`, `0xFFF84138` its `TCTRL`: 0 stops it,
1 starts it.) Put a breakpoint on the red LED's flip, and at every stop
read the stopwatch (`CVAL`, `0xFFF84134`) and the PC's own clock:

```lldb
breakpoint set -a 0x010032c0 -H
```

```lldb
process continue
```

```lldb
memory read -s4 -fu -c1 0xFFF84134
```

```lldb
platform shell date +%s.%N
```

Repeat the last three commands five or six times. One LLDB run:

| Stop | Stopwatch (`CVAL`) | Counts since last stop | ms at 40 MHz | PC clock (s) |
| --- | --- | --- | --- | --- |
| 1 | 4 257 012 289 | | | 1796531731.738 |
| 2 | 4 217 042 444 | 39 969 845 | 999.2 | 1796531732.738 |
| 3 | 4 176 856 563 | 40 185 881 | 1004.6 | 1796531733.744 |
| 4 | 4 136 916 587 | 39 939 976 | 998.5 | 1796531734.741 |
| 5 | 4 097 017 589 | 39 898 998 | 997.5 | 1796531735.740 |
| 6 | 4 056 884 135 | 40 133 454 | 1003.3 | 1796531736.743 |

Over the five periods: 200 128 154 counts = **1000.6 ms** per red flip by
the chip's stopwatch, and 5.005 s / 5 = **1001.0 ms** by the PC's clock.
Wanted: 1000 ms.

Single periods scatter by a few ms because each stop takes the debugger
some milliseconds, and the program cannot flip the LED while it is halted.
The PIT keeps counting meanwhile, so the error does not add up: the
average over many periods is exact.

The earlier GDB run measured all three LEDs together for about 10 s,
with a breakpoint on each LED's flip (70 stops):

| LED | Flips counted | Mean time between flips | Wanted |
| --- | --- | --- | --- |
| red | 10 | 999 ms | 1000 ms |
| green | 20 | 504 ms | 500 ms |
| blue | 40 | 254 ms | 250 ms |

The counts are exactly 1 : 2 : 4, as the design says. Single green and
blue intervals ranged from about 90 to 410 ms, because the program was
halted while the debugger handled another LED's stop; no flip was lost.

### K.3 The clock is right: two clocks agree

Over the whole GDB run, the chip's stopwatch (channel 3) measured
9.897 s and the PC's clock measured 9.897 s: they agree to within
**0.01 %**. The stopwatch counts the PIT clock, so the PIT clock really is
40 MHz, and so the system clock really is 160 MHz (the crystal on the board
is 40 MHz and the PLL multiplies it to 160 MHz).

Put together:

1. the registers hold the right values (K.1);
2. the LEDs flip at the right times, measured inside the chip (K.2);
3. the chip's clock is the frequency the design assumes, measured against
   an independent clock (K.3).

That is a verification of the program on real hardware, done entirely
through the debugger. Afterwards stop the borrowed channel and leave the
program as it was:

```lldb
breakpoint delete
```

```lldb
memory write -s4 0xFFF84138 0
```

```lldb
process detach
```

## Lab report questions

1. Why does the debugger need the `.elf` file, when the chip was programmed
   from the `.hex` file?
2. In Part E, `xTickCount` was 0 at the first stop in `red_task`. Why?
3. In Part G you lit the green LED while the program was halted. What
   would happen to it after `process continue`, and when?
4. Fill in the predicted LED states for stops 2 and 3 of Part H.3 and
   compare them with the table.
5. Why must breakpoints on this board be hardware breakpoints (`-H`)?
6. A breakpoint at `0x010041e0`, one instruction before line 61, would stop
   the program once and never again, although the red LED keeps blinking.
   Explain why, using the `llvm-objdump` listing of Part D.1.
7. The red LED's PIT channel has `LDVAL` = 39 999 999. What would the red
   LED's blink frequency be if the PIT clock were 20 MHz instead of 40 MHz?
   Which measurement of Part K would have shown that?
8. Why do single measured intervals in Part K scatter by several ms while
   the averages are within 0.1 %?
9. Give one advantage and one disadvantage of the optimised Rust build
   compared with the unoptimised C build, from a debugging point of view.

## Appendix 1: LLDB command summary

| Task | LLDB command | Short form |
| --- | --- | --- |
| Connect to the server | `gdb-remote 7224` | |
| Breakpoint on a line (check the address it reports, Part D.1) | `breakpoint set -f main.c -l 61 -H` | |
| Breakpoint on a function | `breakpoint set -n red_task -H` | |
| Breakpoint on an address | `breakpoint set -a 0x010041e2 -H` | |
| List / disable / enable / delete | `breakpoint list`, `breakpoint disable 1`, `breakpoint enable 1`, `breakpoint delete 1` (no number: all) | `br l` |
| Run until a breakpoint | `process continue` | `c` |
| Stop now | Ctrl+C | |
| Step over a line | `thread step-over` | `n` |
| Step into a call | `thread step-in` | `s` |
| Run to the end of this function | `thread step-out` | `finish` |
| One machine instruction | `thread step-inst` | `si` |
| Call chain | `bt` | |
| Local variables | `frame variable` | |
| Global variable | `target variable xTickCount` | |
| C expression | `expression pxCurrentTCB->pcTaskName` | `p` |
| CPU registers | `register read pc lr r1` | |
| Memory, bytes in hex | `memory read -s1 -fx -c3 0xFFFC132B` | |
| Memory, 32-bit words in hex | `memory read -s4 -fx -c4 0xFFF84100` | |
| Write memory | `memory write -s1 0xFFFC132C 0` | |
| Which source line is this address | `image lookup -a 0x010032c0` | |
| Run a shell command | `platform shell date` | |
| Let the program run and disconnect | `process detach` | |
| Leave LLDB | `quit` | |

LLDB can also read its commands from a file: `$LLDB -b -s commands.lldb`
runs every line of `commands.lldb` and exits (`-b`, batch mode). That is how
the measurements of Part K were repeated.

## Appendix 2: Using GDB instead

The GDB of NXP's S32 Design Studio, `powerpc-eabivle-gdb`, works with the
same server. It was used for the first check of the Rust program. Two
things to know:

- It is a 32-bit program that wants `libncurses.so.5` and
  `libtinfo.so.5`, which current Linux distributions no longer ship. Link
  those names to the 32-bit `.so.6` libraries in a directory of your own
  and put it on `LD_LIBRARY_PATH`:

  ```bash
  mkdir -p ~/gdblib
  ```

  ```bash
  ln -sf /usr/lib/i386-linux-gnu/libncurses.so.6 ~/gdblib/libncurses.so.5
  ```

  ```bash
  ln -sf /usr/lib/i386-linux-gnu/libtinfo.so.6 ~/gdblib/libtinfo.so.5
  ```

  ```bash
  LD_LIBRARY_PATH=~/gdblib /usr/local/s32ds-power-linux/powerpc-eabivle-4_9/bin/powerpc-eabivle-gdb out/rgb_led_blink.elf
  ```

- It is GDB 7.8 from 2015 and cannot read the debug information current
  compilers write (DWARF 5): it prints `Dwarf Error: wrong version` and
  knows only function names, not lines or variables. Break on addresses
  (`hbreak *0x010032c0`) and read memory with `x` or `p *(unsigned *)0x...`.

| Task | GDB | LLDB |
| --- | --- | --- |
| Connect | `target remote :7224` | `gdb-remote 7224` |
| Hardware breakpoint | `hbreak *0x010032c0` | `breakpoint set -a 0x010032c0 -H` |
| Continue | `continue` | `process continue` |
| Read 4 words | `x/4xw 0xFFF84100` | `memory read -s4 -fx -c4 0xFFF84100` |
| Write a word | `set {int}0xFFF84138 = 1` | `memory write -s4 0xFFF84138 1` |
| Reset the chip | `monitor reset` | quit, start the server again and reconnect: connecting resets |
| Disconnect | `detach` | `process detach` |

LLDB reads the DWARF 5 debug information, so it shows source lines and
variables: use it for this lab.

## Appendix 3: Troubleshooting

| Symptom | Cause and fix |
| --- | --- |
| `make flash` fails to open the probe | The server, LLDB or another flasher still holds it. Quit LLDB and stop `opensda-server` (Ctrl+C in its terminal) |
| `gdb-remote 7224` says the connection was refused | The server is not running, or it exited after the last session (`-singlesession`). Start it again (Part B) |
| `Breakpoint 1: no locations (pending)` | No instruction starts at that line: optimised code (Part J), a blank or comment line, or the wrong file name. Try the next line, a function name or an address |
| `error: Process is running` | The program is running: press Ctrl+C first |
| A breakpoint stops once and never again, or never | It landed on an instruction outside the loop, or in the middle of one: a toolchain older than the line-table fix puts lines 2 bytes early (Part D.1). Find the loop's first instruction with `llvm-objdump` and break on its address, or update `/opt/e200-toolchain` |
| `error: use of undeclared identifier 'SIUL2'` | A C macro, not a variable: use the register's address (Part E) |
| LLDB's `disassemble` shows nonsense instructions | It does not decode VLE: use `llvm-objdump --mattr=+vle` (Part F) |
| The LEDs do not blink after the session | The program is halted: `process detach`, or reset the board with its reset button |
