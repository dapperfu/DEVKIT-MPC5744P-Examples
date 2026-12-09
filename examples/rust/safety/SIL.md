# SIL reports: Rust examples, safety

One section per flash file of [`examples/rust/safety`](.). Each image is `rust/out/<name>.elf`, built by `make rust` (release profile) from commit b7af6f6, and runs the way the [SIL reports of the C examples](../../) describe.

## SIL report: fccu

**Result: BLOCKED.** The FCCU setup waits for `FCCU_CTRL[OPS]`; FCCU is not modelled and the bit never sets.

### Image

- Flash file: `rust/out/fccu.elf` from [`fccu.rs`](fccu.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM | clock setup | MC_ME not modelled ([B1](../../../SIL_BLOCKING.md#b1)) | runs on |
| FCCU | fake fault, SAFE mode, clear | not modelled ([B6](../../../SIL_BLOCKING.md#b6)) | **blocked** |
| SIUL2 | SW1, SW2, red LED | modelled | not reached |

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

- About 27 million reads of the FCCU slot in 3 s; the button presses have no effect.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 2 |  | 0.176 on, 0.176 off |

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `fccu` | 46872255 | 2 | 0x0, 0x80, 0x90 |
| `mc_cgm` | 0 | 1 | 0x108 |
| `mc_me` | 2 | 7 | 0x0, 0x4, 0x28, 0x2c, 0x30 |

Other model messages (`-d unimp,guest_errors`):

- `2x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0x140` (PC 0x01003512), after 92.82 s of host time.

### Blocking

- [B6: FCCU](../../../SIL_BLOCKING.md#b6)
- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/fccu.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: flash_ecc_error_injection

**Result: BLOCKED.** The clock setup waits for `MC_ME_GS[S_PLL0]`, which never sets. Past that, flash over-programming, ECC errors, MEMU and FCCU are not modelled.

### Image

- Flash file: `rust/out/flash_ecc_error_injection.elf` from [`flash_ecc_error_injection.rs`](flash_ecc_error_injection.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | clock and mode setup | MC_ME not modelled, reads 0 ([B1](../../../SIL_BLOCKING.md#b1)) | **blocked**: `MC_ME_GS[S_PLL0]` never becomes true, so `main` never gets past the clock setup |
| C55FMC | over-program a flash word | not modelled ([B7](../../../SIL_BLOCKING.md#b7)) | not reached |
| MEMU | error report | not modelled ([B7](../../../SIL_BLOCKING.md#b7)) | not reached |
| FCCU | alarm interrupt | not modelled ([B6](../../../SIL_BLOCKING.md#b6)) | not reached |
| LINFlexD_1 | terminal output | modelled | not reached |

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

#### Pins and LEDs

No pin or LED driven by the firmware changed.

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 1 | 2 | 0x100, 0x108 |
| `mc_me` | 62496358 | 6 | 0x0, 0x4, 0x2c, 0x80 |

Other model messages (`-d unimp,guest_errors`):

- `5x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0xba` (PC 0x010036a4), after 121.89 s of host time.

### Blocking

- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)
- [B7: MEMU, C55FMC flash over-programming and flash ECC](../../../SIL_BLOCKING.md#b7)
- [B6: FCCU](../../../SIL_BLOCKING.md#b6)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/flash_ecc_error_injection.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: siul_register_protection

**Result: FAIL (model gap).** The program runs to its end, but the protection does not work: writes to the SIUL2 lock mirror and lock bits are ignored, so the soft-locked and hard-locked IFER0 take every new value.

### Image

- Flash file: `rust/out/siul_register_protection.elf` from [`siul_register_protection.rs`](siul_register_protection.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| SIUL2 REG_PROT | soft lock, unlock, hard lock of IFER0 | not modelled: the mirror at 0xFFFC2000 and the lock bits are reserved offsets ([B15](../../../SIL_BLOCKING.md#b15)) | **fail** |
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

### Observed

- The UART lacks "SIUL2_IFER0 stays 0x11111111" after the soft lock and the line that the hard lock held: `LockedRegisterUnchanged` and `RegisterLockMaintained` stay 0.
- QEMU: `mpc5744p-siul2: write of reserved offset` (7 times) and `the glitch filters are not modelled (IFER0 …)`.

#### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `net:PD9` | 1 |  | 0.175 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.175 high |

#### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 1667 bytes:

```text
Welcome to the XDEVKIT-MPC5744P SIUL register protection code example!

SIUL2 register lock is achieved by writing to registers in specific memory locations. Parallel SIUL2 register types have been declared in main.c and assigned to these specific memory locations to simplify writing to these memory locations.  The lock-bits registers have their own unique bit assignments. These are also declared in main.c.

Press any key to continue.

The register SIUL2_IFER0 is softlocked with the value 0x11111111 by writing to the register SIUL2_REGLOCK_IFER0. This register mirrors SIUL2_IFER0.

Attempt is made to write 0x22222222 to SIUL2_IFER0.

Attempt is also made to write 0x33333333 to SIUL2_REGLOCK_IFER0.

Press any key to continue.

Clear the softlock by writing to SIUL2_LOCKBITS_SSLB14[WE0]. Setting this writes to the corresponding SIUL2_LOCKBITS_SSLB14[SLB0] bit. SIUL2_IFER0 has SIUL2 module offset 0x38 (56d). Each SIUL2_LOCKBITS_SSLBn register handles 4 SIUL2 registers. So SSLB index is 56/14 = 14, hence SIUL2_LOCKBITS_SSLB14.

Write the value 0x44444444 directly to SIUL2_IFER0.

Now that softlock has been cleared, SIUL2_IFER0 is again responsive to write requests. SIUL2_IFER0 now contains 0x44444444.

Press any key to continue.

Now attempt to hardlock SIUL2_IFER0. First softlock SIUL2_IFER0 with the value 0x55555555.

Hardlock all register protection registers by setting SIUL2_GLOBALLOCK_GCR[HLB]. This bit can only be cleared by a system reset.

Attempt to clear the softlock on SIUL2_IFER0, then write 0x66666666 directly to SIUL2_IFER0 and through SIUL2_REGLOCK_IFER0.

End of MPC5744P register protection test.
```

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 2 | 5 | 0x0, 0x4, 0x2c, 0x84, 0x11b |

Other model messages (`-d unimp,guest_errors`):

- `7x mpc5744p-siul2: write of reserved offset 0x…`
- `4x mpc5744p-cgm: register 0x… is stored but not modelled`
- `3x mpc5744p-siul2: the glitch filters are not modelled (IFER0 0x…)`
- `1x mpc5744p-siul2: read of reserved offset 0x…`

#### Where the program was at the end

`main+0x566` (PC 0x010036a6), after 0.58 s of host time.

### Blocking

- [B15: SIUL2 register protection](../../../SIL_BLOCKING.md#b15)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/siul_register_protection.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.

## SIL report: xbic_dma

**Result: BLOCKED.** The clock setup waits for MC_ME, which never reports the new mode. Past that, XBIC and DMA are not modelled.

### Image

- Flash file: `rust/out/xbic_dma.elf` from [`xbic_dma.rs`](xbic_dma.rs)
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

### Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | clock and mode setup | MC_ME not modelled, reads 0 ([B1](../../../SIL_BLOCKING.md#b1)) | **blocked**: `MC_ME_GS` never becomes true, so `main` never gets past the clock setup |
| XBIC_0/1 | error injection on the DMA-SRAM path | not modelled ([B8](../../../SIL_BLOCKING.md#b8)) | not reached |
| DMA_0, DMAMUX_0 | the watched transfer | not modelled ([B5](../../../SIL_BLOCKING.md#b5)) | not reached |
| LINFlexD_1 | error report | modelled | not reached |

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

#### Pins and LEDs

No pin or LED driven by the firmware changed.

#### UART

Nothing was written on either LINFlexD.

#### CAN

No CAN interface was attached for this run (the example does not use CAN).

#### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 1 | 2 | 0x100, 0x108 |
| `mc_me` | 62496356 | 8 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b |

Other model messages (`-d unimp,guest_errors`):

- `5x mpc5744p-cgm: register 0x… is stored but not modelled`

#### Where the program was at the end

`main+0x138` (PC 0x01003278), after 108.5 s of host time.

### Blocking

- [B1: MC_ME mode entry and clock status](../../../SIL_BLOCKING.md#b1)
- [B8: XBIC_0/1 crossbar integrity checker](../../../SIL_BLOCKING.md#b8)
- [B5: eDMA (DMA_0) and DMAMUX_0/1](../../../SIL_BLOCKING.md#b5)

### Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf rust/out/xbic_dma.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
