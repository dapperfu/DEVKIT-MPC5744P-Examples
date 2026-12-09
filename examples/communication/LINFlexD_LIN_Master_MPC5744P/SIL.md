# SIL report: LINFlexD_LIN_Master_MPC5744P

**Result: BLOCKED.** The master never sends a frame. It configures LINFlexD_0 with one LINCR1 write that leaves Sleep and enters Initialization; the model refuses the configuration bits of that write, and the master then waits forever for DTF in `transmitLINframe_0`.

## Image

- Flash file: `LINFlexD_LIN_Master_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| LINFlexD_0 | LIN master, 10.4 kbit/s, frames 0x35 and 0x15 | modelled; refuses this init sequence ([B16](../../../SIL_BLOCKING.md#b16)) | **blocked**: no frame |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |

## Stimulus

| Virtual time | Stimulus |
| --- | --- |
| 0 ms | potentiometer RV1 at 0 (`part:RV1`) |
| 1000 ms | SW1 pressed (`part:SW1` = 1) |
| 1200 ms | SW1 released |
| 1400 ms | SW2 pressed |
| 1600 ms | SW2 released |
| 1800 ms | potentiometer at 4095 |
| 2000 ms | CAN frame 0x123 `01 02 03 04 05 06 07 08` on vcan0 (CAN examples only) |
| 2200 ms | potentiometer at 2048 |

A second run paired this image with `LINFlexD_LIN_Slave_MPC5744P` on two machines whose LINFlexD_0 (`serial0`) shared a Unix socket. Neither sent a byte; the master stopped in the same place.

## Observed

- The welcome text and "Press any key" come out of LINFlexD_1; the LIN transceiver's echo answers the prompt.
- QEMU: `linflexd_0: LINCR1 configuration bits are read-only outside Initialization mode`.
- LINFlexD_0 writes one 0x00 byte (the break of the bus model) and nothing after it.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PD9` | 1 |  | 0.191 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.191 high |
| `net:TXD_USB_UART` | 1 |  | 0.191 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 140 bytes:

```text
Welcome to the XDEVKIT-MPC5744P LIN Master code example!

The LIN Master receive buffer is 0x00000000.

Press any key to continue...
```

LINFlexD_0 (PB2/PB3, QEMU `serial0`), 1 bytes:

```text
\x00
```

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 3 | 7 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b, 0x18c |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `1x linflexd_0: LINCR1 configuration bits are read-only outside Initialization mode`

### Where the program was at the end

`transmitLINframe_0+0x36` (PC 0x01002e72), after 8.22 s of host time.

## Blocking

- [B16: LINFlexD LIN mode entry from Sleep](../../../SIL_BLOCKING.md#b16)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/communication/LINFlexD_LIN_Master_MPC5744P/LINFlexD_LIN_Master_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
