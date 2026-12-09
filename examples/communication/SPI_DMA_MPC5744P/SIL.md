# SIL report: SPI_DMA_MPC5744P

**Result: BLOCKED.** The transfer is moved by eDMA, which is not modelled, between DSPI_1 and DSPI_2 (slave mode not modelled, jumpers needed). The receive buffer stays all zero.

## Image

- Flash file: `SPI_DMA_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| DMA_0, DMAMUX_0/1 | feed DSPI_1, empty DSPI_2 | not modelled ([B5](../../../SIL_BLOCKING.md#b5)) | **blocked** |
| DSPI_1 | master | modelled | not reached |
| DSPI_2 | slave | slave mode not modelled ([B13](../../../SIL_BLOCKING.md#b13)) | **blocked** |
| board wiring | DSPI_1 ↔ DSPI_2 jumpers | not possible ([B14](../../../SIL_BLOCKING.md#b14)) | **blocked** |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SMPU_0, XBAR_0, PBRIDGE_0/1 | bus setup | unimplemented slots, writes ignored | harmless |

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

- The UART prints TransmitBuffer (0x00010000 …), then a ReceiveBuffer of zeros, then "Press any key".

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PA1` | 1 |  | 4.999 periph |
| `net:PA5` | 1 |  | 4.998 high |
| `net:PA6` | 1 |  | 4.998 low |
| `net:PA7` | 1 |  | 4.998 low |
| `net:PD9` | 1 |  | 0.191 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.191 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 6328 bytes:

```text
Welcome to the XDEVKIT-MPC5744P SPI-DMA code example!

TransmitBuffer's contents are:
0x00010000, 0x00010001, 0x00010002, 0x00010003, 0x00010004, 0x00010005, 0x00010006, 0x00010007, 0x00010008, 0x00010009, 0x0001000A, 0x0001000B, 0x0001000C, 0x0001000D, 0x0001000E, 0x0001000F, 0x00010010, 0x00010011, 0x00010012, 0x00010013, 0x00010014, 0x00010015, 0x00010016, 0x00010017, 0x00010018, 0x00010019, 0x0001001A, 0x0001001B, 0x0001001C, 0x0001001D, 0x0001001E, 0x0001001F, 0x00010020, 0x00010021, 0x00010022, 0x00010023, 0x00010024, 0x00010025, 0x00010026, 0x00010027, 0x00010028, 0x00010029, 0x0001002A, 0x0001002B, 0x0001002C, 0x0001002D, 0x0001002E, 0x0001002F, 0x00010030, 0x00010031, 0x00010032, 0x00010033, 0x00010034, 0x00010035, 0x00010036, 0x00010037, 0x00010038, 0x00010039, 0x0001003A, 0x0001003B, 0x0001003C, 0x0001003D, 0x0001003E, 0x0001003F, 0x00010040, 0x00010041, 0x00010042, 0x00010043, 0x00010044, 0x00010045, 0x00010046, 0x00010047, 0x00010048, 0x00010049, 0x0001004A, 0x0001004B, 0x0001004C, 0x0001004D, 0x0001004E, 0x0001004F, 0x00010050, 0x00010051, 0x00010052, 0x00010053, 0x00010054, 0x00010055, 0x00010056, 0x00010057, 0x00010058, 0x00010059, 0x0001005A, 0x0001005B, 0x0001005C, 0x0001005D, 0x0001005E, 0x0001005F, 0x00010060, 0x00010061, 0x00010062, 0x00010063, 0x00010064, 0x00010065, 0x00010066, 0x00010067, 0x00010068, 0x00010069, 0x0001006A, 0x0001006B, 0x0001006C, 0x0001006D, 0x0001006E, 0x0001006F, 0x00010070, 0x00010071, 0x00010072, 0x00010073, 0x00010074, 0x00010075, 0x00010076, 0x00010077, 0x00010078, 0x00010079, 0x0001007A, 0x0001007B, 0x0001007C, 0x0001007D, 0
[...]
 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000

Press any key to continue.
```

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `dma_0` | 36 | 85 | 0x0, 0x18, 0x100, 0x101, 0x102, 0x103, 0x104, 0x105 … |
| `dmamux_0` | 0 | 1 | 0xf |
| `dmamux_1` | 0 | 1 | 0x0 |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 6 | 10 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0xe4, 0x11b, 0x122 … |
| `pbridge_0` | 1 | 1 | 0x0 |
| `pbridge_1` | 1 | 1 | 0x0 |
| `smpu_0` | 6 | 15 | 0x0, 0x400, 0x404, 0x408, 0x40c, 0x410, 0x414, 0x418 … |
| `xbar_0` | 0 | 3 | 0x0, 0x400, 0x500 |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`main+0xb0` (PC 0x01002c30), after 6.91 s of host time.

## Blocking

- [B5: eDMA (DMA_0) and DMAMUX_0/1](../../../SIL_BLOCKING.md#b5)
- [B13: DSPI slave mode](../../../SIL_BLOCKING.md#b13)
- [B14: Wires between header pins](../../../SIL_BLOCKING.md#b14)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/communication/SPI_DMA_MPC5744P/SPI_DMA_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
