# SIL report: XCP_CanFlash

**Result: PASS in simulation, 47 of 47 checks. Not run on a board yet.**

## Set-up

- Images: the committed [`XCP_CanFlash_Boot.elf`](XCP_CanFlash_Boot/XCP_CanFlash_Boot.elf) and [`XCP_CanFlash.hex`](XCP_CanFlash.hex), built with LLVM
- Simulator: `e200-sim` of e200-rs, board `DEVKIT-MPC5744P-rev-E1`, strict mode. It models the flash controller (C55FMC) with read-while-write partitions and erase times, and the reset generation module. The QEMU fork has the flash as ROM and cannot test this.
- Run: 2026-12-31, by [`sim_test.py`](sim_test.py) (`make sim-test E200_RS=...`)

## Checked

| Case | What happens |
| --- | --- |
| `flash` | Bootloader alone: waits, is programmed, the application starts. Programmed again from the running application. PROGRAM_START and DISCONNECT without a change returns to the application |
| `button` | `Hello_World_PLL_Interrupt`, which has no XCP, is programmed and runs; SW1 during a reset brings the bootloader back |
| `errors` | Erasing the bootloader, data flash or a part of a sector is refused; so are commands out of sequence, a lost frame, a doubleword programmed twice and an image without a boot header. Segments that share a doubleword |
| `ecc` | An uncorrectable ECC error in the boot header does not stop the bootloader |
| `power-loss-*` | Power loss during the erase, after it, halfway through programming and before PROGRAM_RESET: the bootloader waits, and programming works again |

Also run once by hand:

- `xcp_flash.py` over a virtual SocketCAN interface (`e200-sim run --can dut.CAN0=vcan0`), from the bootloader and from the running application
- the CMake build, in the cases `flash` and `power-loss-half`
- `qemu_test.py`: the application without a bootloader still sends 0x120, answers XCP, and offers no programming

## Not covered

- A real board: flash times, the CAN transceiver, SW1 at reset and the FRET register over a real functional reset
- A build with NXP GCC
- Commercial XCP tools; only `xcp_flash.py` was the master
- An erase cut off by power loss leaves the old contents in the simulator. On the chip the cells can read as anything, which the `ecc` case covers for the boot header only.
