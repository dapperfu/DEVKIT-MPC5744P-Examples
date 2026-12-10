# SIL reports: Rust examples, communication

One section per flash file of [`examples/rust/communication`](.). Each image is `rust/out/<name>.elf`, built by `make rust` (release profile) from commit b7af6f6, and runs the way the [SIL reports of the C examples](../../) describe.

## SIL report: flexcan

**Result: PASS.** FlexCAN_2 in loop-back sends "Hello" to itself, the receive buffer gets it, and the UART says so.

### Image

- Flash file: `rust/out/flexcan.elf` from [`flexcan.rs`](flexcan.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: FlexCAN_0 on `canbus0`, bridged to the host SocketCAN interface `vcan0`
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| FlexCAN_2 | loop-back transmit and receive | modelled | pass |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SIUL2 | red LED | modelled | pass |

### Stimulus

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

### Observed

- UART: "After CAN transmission, RxData reads Hello" and "MPC5744P CAN transmission test done."
- As in C, the loop drives the red LED and its output buffer on every pass (about 660 000 changes a second).
- Nothing reaches vcan0: loop-back on CAN_2.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 1983984 |  | 0.202 on, 0.218 off, 0.221 on, 0.221 off, 0.224 on, 0.224 off … |
| `net:PD9` | 1 |  | 0.181 high |
| `net:PF14` | 1 |  | 0.18 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.181 high |

#### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 184 bytes:

```text
Welcome to the MPC5744P FlexCAN code example!

Before CAN transmission, RxDATA is empty.

After CAN transmission, RxData reads Hello\x00\x00\x00.

MPC5744P CAN transmission test done.
```

#### CAN

| ID | Direction | Frames in 3 s | Mean period | Samples |
| --- | --- | --- | --- | --- |
| 0x123 | harness → board | 1 |  | 2000 ms `0102030405060708` |

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 3 | 7 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x10d, 0x11b |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`_RINvCs3ilJ9HZNTlX_7flexcan3runINtNtCs2UruOOjMLsa_8mpc5744p7generic6PeriphNtNtBx_5can_013RegisterBlockKjffec8000_EIBt_NtNtBx_11linflex_d_013RegisterBlockKjffe90000_EEB2_+0x15e` (PC 0x01003516), after 191.05 s of host time.

### Blocking

None: every peripheral this image uses is modelled.

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/flexcan.elf --ms 3000 --stimulus stimulus.json --can-if vcan0 --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: linflexd_uart

**Result: PASS.** The test message comes out of LINFlexD_1.

### Image

- Flash file: `rust/out/linflexd_uart.elf` from [`linflexd_uart.rs`](linflexd_uart.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SIUL2 | RGB LED, PA9/PA10 | modelled | pass |

### Stimulus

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

### Observed

- QEMU wires LINFlexD_1 (PD9/PD12) to the LIN transceiver, as the Rev. E1 schematic does, not to the OpenSDA port; the text is captured on `serial1`.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 2 |  | 0.176 on, 0.176 off |
| `led:D7-green` | 2 |  | 0.175 on, 0.175 off |
| `led:D7-red` | 2 |  | 0.175 on, 0.175 off |
| `net:LT_PA10` | 1 |  | 0.176 low |
| `net:PA10` | 1 |  | 0.176 low |
| `net:PA9` | 1 |  | 0.176 low |
| `net:PD9` | 1 |  | 0.177 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.177 high |

#### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 102 bytes:

```text
This is the DEVKIT-MPC5744P UART test.  If you see this in your PC terminal, test was successful.
\x00
```

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 2 | 6 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0x252` (PC 0x01003392), after 1.48 s of host time.

### Blocking

None: every peripheral this image uses is modelled.

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/linflexd_uart.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: linflexd_lin_master

**Result: BLOCKED.** The master never sends a frame: its LINFlexD_0 configuration is written outside Initialization mode as the model sees it, and is refused. It waits in `main`.

### Image

- Flash file: `rust/out/linflexd_lin_master.elf` from [`linflexd_lin_master.rs`](linflexd_lin_master.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| LINFlexD_0 | LIN master, 10.4 kbit/s, frames 0x35 and 0x15 | modelled; refuses this init sequence ([B16](../../../SIL_BLOCKING.md#b16)) | **blocked**: no frame |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |

### Stimulus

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

A second run paired it with `linflexd_lin_slave` over a shared LINFlexD_0 socket; no frame was exchanged.

### Observed

- The welcome text and "Press any key" come out of LINFlexD_1; the LIN transceiver's echo answers the prompt.
- QEMU: `linflexd_0: LINCR1 configuration bits are read-only outside Initialization mode`.
- LINFlexD_0 writes one 0x00 byte (the break of the bus model) and nothing after it.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PD9` | 1 |  | 0.176 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.176 high |
| `net:TXD_USB_UART` | 1 |  | 0.176 high |

#### UART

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

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 3 | 7 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b, 0x18c |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `1x linflexd_0: LINCR1 configuration bits are read-only outside Initialization mode`

#### Where the program was at the end

`main+0x336` (PC 0x01003476), after 12.53 s of host time.

### Blocking

- [B16: LINFlexD LIN mode entry from Sleep](../../../SIL_BLOCKING.md#b16)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/linflexd_lin_master.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: linflexd_lin_slave

**Result: BLOCKED.** The slave's LINFlexD_0 configuration is refused as for the master; paired with `linflexd_lin_master`, no frame is exchanged.

### Image

- Flash file: `rust/out/linflexd_lin_slave.elf` from [`linflexd_lin_slave.rs`](linflexd_lin_slave.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| LINFlexD_0 | LIN slave, receive 0x35, answer 0x15 with "World" | modelled; refuses this init sequence ([B16](../../../SIL_BLOCKING.md#b16)) | **blocked** |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |

### Stimulus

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

A second run paired it with the master over a shared LINFlexD_0 socket; see the master's report.

### Observed

- QEMU: `linflexd_0: LINCR1 configuration bits are read-only outside Initialization mode`.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PD9` | 1 |  | 0.176 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.176 high |
| `net:TXD_USB_UART` | 1 |  | 0.176 high |

#### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 133 bytes:

```text
Welcome to the XDEVKIT-MPC5744P LIN Slave code example!

No transfer has been made. The LIN slave receive buffer is 0x00000000.
```

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 3 | 7 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b, 0x18c |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `1x linflexd_0: LINCR1 configuration bits are read-only outside Initialization mode`

#### Where the program was at the end

`main+0x2c0` (PC 0x01003400), after 11.88 s of host time.

### Blocking

- [B16: LINFlexD LIN mode entry from Sleep](../../../SIL_BLOCKING.md#b16)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/linflexd_lin_slave.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: spi

**Result: BLOCKED.** DSPI_1 clocks its word out, but DSPI_2 is a slave and the model has no slave mode; the board also needs jumpers. The program waits in `main` for DSPI_2.

### Image

- Flash file: `rust/out/spi.elf` from [`spi.rs`](spi.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| DSPI_1 | master, sends 0x5678 | modelled | runs: SCK and SOUT toggle |
| DSPI_2 | slave, sends 0x1234 | slave mode not modelled ([B13](../../../SIL_BLOCKING.md#b13)) | **blocked** |
| board wiring | DSPI_1 ↔ DSPI_2 jumpers | not possible ([B14](../../../SIL_BLOCKING.md#b14)) | **blocked** |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SMPU_0 | memory protection setup | unimplemented slot, writes ignored | harmless |

### Stimulus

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

### Observed

- QEMU: `DSPI2: slave mode is not modelled`.
- The UART says "SPI transfer has happened." and stops before printing the received words.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PA1` | 1 |  | 0.178 periph |
| `net:PA5` | 3 |  | 0.178 high, 0.232 low, 0.31 high |
| `net:PA6` | 33 |  | 0.178 low, 0.232 high, 0.234 low, 0.237 high, 0.239 low, 0.242 high … |
| `net:PA7` | 10 | 0.0 ms | 0.177 periph, 0.178 low, 0.234 high, 0.239 low, 0.244 high, 0.249 low … |
| `net:PD9` | 1 |  | 0.176 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.176 high |

#### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 292 bytes:

```text
Welcome to the XDEVKIT-MPC5744P SPI transfer code example!

SPI has not yet transferred. SPI slave (SPI_2) sends 0x00001234 and SPI master (SPI_1) sends 0x00005678

RecDataMaster is 0x00000000.

RecDataSlave is 0x00000000.

Press any key to continue.

SPI transfer has happened.
```

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 4 | 8 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b, 0x122, 0x191 |
| `smpu_0` | 6 | 15 | 0x0, 0x400, 0x404, 0x408, 0x40c, 0x410, 0x414, 0x418 … |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `2x DSPI2: slave mode is not modelled`

#### Where the program was at the end

`main+0x390` (PC 0x010034d0), after 12.98 s of host time.

### Blocking

- [B13: DSPI slave mode](../../../SIL_BLOCKING.md#b13)
- [B14: Wires between header pins](../../../SIL_BLOCKING.md#b14)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/spi.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: spi_dma

**Result: BLOCKED.** The transfer is moved by eDMA, which is not modelled, between DSPI_1 and DSPI_2 (slave mode not modelled, jumpers needed). The receive buffer stays all zero.

### Image

- Flash file: `rust/out/spi_dma.elf` from [`spi_dma.rs`](spi_dma.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| DMA_0, DMAMUX_0/1 | feed DSPI_1, empty DSPI_2 | not modelled ([B5](../../../SIL_BLOCKING.md#b5)) | **blocked** |
| DSPI_1 | master | modelled | not reached |
| DSPI_2 | slave | slave mode not modelled ([B13](../../../SIL_BLOCKING.md#b13)) | **blocked** |
| board wiring | DSPI_1 ↔ DSPI_2 jumpers | not possible ([B14](../../../SIL_BLOCKING.md#b14)) | **blocked** |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SMPU_0, XBAR_0, PBRIDGE_0/1 | bus setup | unimplemented slots, writes ignored | harmless |

### Stimulus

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

### Observed

- The UART prints TransmitBuffer (0x00010000 …), then a ReceiveBuffer of zeros, then "Press any key".

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PA1` | 1 |  | 1.966 periph |
| `net:PA5` | 1 |  | 1.966 high |
| `net:PA6` | 1 |  | 1.965 low |
| `net:PA7` | 1 |  | 1.965 low |
| `net:PD9` | 1 |  | 0.185 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.185 high |

#### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 6328 bytes:

```text
Welcome to the XDEVKIT-MPC5744P SPI-DMA code example!

TransmitBuffer's contents are:
0x00010000, 0x00010001, 0x00010002, 0x00010003, 0x00010004, 0x00010005, 0x00010006, 0x00010007, 0x00010008, 0x00010009, 0x0001000A, 0x0001000B, 0x0001000C, 0x0001000D, 0x0001000E, 0x0001000F, 0x00010010, 0x00010011, 0x00010012, 0x00010013, 0x00010014, 0x00010015, 0x00010016, 0x00010017, 0x00010018, 0x00010019, 0x0001001A, 0x0001001B, 0x0001001C, 0x0001001D, 0x0001001E, 0x0001001F, 0x00010020, 0x00010021, 0x00010022, 0x00010023, 0x00010024, 0x00010025, 0x00010026, 0x00010027, 0x00010028, 0x00010029, 0x0001002A, 0x0001002B, 0x0001002C, 0x0001002D, 0x0001002E, 0x0001002F, 0x00010030, 0x00010031, 0x00010032, 0x00010033, 0x00010034, 0x00010035, 0x00010036, 0x00010037, 0x00010038, 0x00010039, 0x0001003A, 0x0001003B, 0x0001003C, 0x0001003D, 0x0001003E, 0x0001003F, 0x00010040, 0x00010041, 0x00010042, 0x00010043, 0x00010044, 0x00010045, 0x00010046, 0x00010047, 0x00010048, 0x00010049, 0x0001004A, 0x0001004B, 0x0001004C, 0x0001004D, 0x0001004E, 0x0001004F, 0x00010050, 0x00010051, 0x00010052, 0x00010053, 0x00010054, 0x00010055, 0x00010056, 0x00010057, 0x00010058, 0x00010059, 0x0001005A, 0x0001005B, 0x0001005C, 0x0001005D, 0x0001005E, 0x0001005F, 0x00010060, 0x00010061, 0x00010062, 0x00010063, 0x00010064, 0x00010065, 0x00010066, 0x00010067, 0x00010068, 0x00010069, 0x0001006A, 0x0001006B, 0x0001006C, 0x0001006D, 0x0001006E, 0x0001006F, 0x00010070, 0x00010071, 0x00010072, 0x00010073, 0x00010074, 0x00010075, 0x00010076, 0x00010077, 0x00010078, 0x00010079, 0x0001007A, 0x0001007B, 0x0001007C, 0x0001007D, 0
[...]
 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000

Press any key to continue.
```

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `dma_0` | 0 | 57 | 0x0, 0x18, 0x100, 0x101, 0x102, 0x103, 0x104, 0x105 … |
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

#### Where the program was at the end

`main+0x5de` (PC 0x0100371e), after 13.25 s of host time.

### Blocking

- [B5: eDMA (DMA_0) and DMAMUX_0/1](../../../SIL_BLOCKING.md#b5)
- [B13: DSPI slave mode](../../../SIL_BLOCKING.md#b13)
- [B14: Wires between header pins](../../../SIL_BLOCKING.md#b14)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/spi_dma.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
