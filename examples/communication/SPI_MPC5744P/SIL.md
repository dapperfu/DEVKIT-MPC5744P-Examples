# SIL report: SPI_MPC5744P

**Result: BLOCKED.** DSPI_1 (master) clocks its word out, but DSPI_2 is a slave and the model has no slave mode; the board also needs jumper wires from DSPI_1 to DSPI_2, which the harness cannot fit. The program waits in `read_data_DSPI_2`.

## Image

- Flash file: `SPI_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| DSPI_1 | master, sends 0x5678 | modelled | runs: SCK and SOUT toggle |
| DSPI_2 | slave, sends 0x1234 | slave mode not modelled ([B13](../../../SIL_BLOCKING.md#b13)) | **blocked** |
| board wiring | DSPI_1 ↔ DSPI_2 jumpers | not possible ([B14](../../../SIL_BLOCKING.md#b14)) | **blocked** |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SMPU_0 | memory protection setup | unimplemented slot, writes ignored | harmless |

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

## Observed

- QEMU: `DSPI2: slave mode is not modelled`.
- The UART says "SPI transfer has happened." and stops before printing the received words.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PA1` | 1 |  | 0.189 periph |
| `net:PA5` | 3 |  | 0.189 high, 0.321 low, 0.399 high |
| `net:PA6` | 33 |  | 0.189 low, 0.322 high, 0.324 low, 0.327 high, 0.329 low, 0.332 high … |
| `net:PA7` | 10 | 0.0 ms | 0.188 periph, 0.189 low, 0.324 high, 0.329 low, 0.334 high, 0.339 low … |
| `net:PD9` | 1 |  | 0.187 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.187 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 292 bytes:

```text
Welcome to the XDEVKIT-MPC5744P SPI transfer code example!

SPI has not yet transferred. SPI slave (SPI_2) sends 0x00001234 and SPI master (SPI_1) sends 0x00005678

RecDataMaster is 0x00000000.

RecDataSlave is 0x00000000.

Press any key to continue.

SPI transfer has happened.
```

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 4 | 8 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b, 0x122, 0x191 |
| `smpu_0` | 6 | 15 | 0x0, 0x400, 0x404, 0x408, 0x40c, 0x410, 0x414, 0x418 … |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `2x DSPI2: slave mode is not modelled`

### Where the program was at the end

`read_data_DSPI_2+0x12` (PC 0x01003332), after 6.85 s of host time.

## Blocking

- [B13: DSPI slave mode](../../../SIL_BLOCKING.md#b13)
- [B14: Wires between header pins](../../../SIL_BLOCKING.md#b14)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/communication/SPI_MPC5744P/SPI_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
