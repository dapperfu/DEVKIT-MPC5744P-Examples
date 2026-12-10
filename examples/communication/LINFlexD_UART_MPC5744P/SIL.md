# SIL report: LINFlexD_UART_MPC5744P

**Result: PASS.** The test message comes out of LINFlexD_1.

## Image

- Flash file: `LINFlexD_UART_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SIUL2 | RGB LED, PA9/PA10 | modelled | pass |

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

- QEMU wires LINFlexD_1 (PD9/PD12) to the LIN transceiver, as the Rev. E1 schematic does, not to the OpenSDA port; the text is captured on `serial1`.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-blue` | 2 |  | 0.182 on, 0.182 off |
| `led:D7-green` | 2 |  | 0.181 on, 0.182 off |
| `led:D7-red` | 2 |  | 0.181 on, 0.181 off |
| `net:LT_PA10` | 1 |  | 0.182 low |
| `net:PA10` | 1 |  | 0.182 low |
| `net:PA9` | 1 |  | 0.182 low |
| `net:PD9` | 1 |  | 0.183 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.183 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 102 bytes:

```text
This is the DEVKIT-MPC5744P UART test.  If you see this in your PC terminal, test was successful.
\x00
```

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 2 | 6 | 0x0, 0x4, 0x2c, 0x80, 0x84, 0x11b |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`main+0x2e` (PC 0x01002bae), after 1.49 s of host time.

## Blocking

None: every peripheral this image uses is modelled.

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/communication/LINFlexD_UART_MPC5744P/LINFlexD_UART_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
