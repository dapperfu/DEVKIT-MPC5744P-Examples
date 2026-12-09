# SIL report: eDMA_MPC5744P

**Result: BLOCKED.** The software-started DMA copy of "Hello World" never happens: DMA_0 is not modelled, and the program polls its status for the whole run.

## Image

- Flash file: `eDMA_MPC5744P.elf`, built by `make` in this directory (default LLVM toolchain) from commit b7af6f6
- Simulator: `qemu-system-ppc` of the e200 fork, powerpc-vle-qemu 11.1.92 (git 29fba112da), `-M devkit-mpc5744p` with core e200z4251n3, `-icount shift=4` (16 ns per instruction), strict lockstep through the harness interface (`sil=`), 1 ms quantum, 3 s of virtual time
- CAN: no CAN interface attached
- Run: 2026-12-09, by [`tests/sil_survey.py`](../../../tests/sil_survey.py); every time below is virtual time from the first lockstep boundary

## Peripherals

| Peripheral | Used for | In the QEMU model | SIL result |
| --- | --- | --- | --- |
| MC_ME, MC_CGM, PLLDIG, XOSC | PLL0 at 160 MHz, mode change to DRUN/RUN0 | MC_CGM registers stored; MC_ME, PLLDIG and XOSC not ([B1](../../../SIL_BLOCKING.md#b1)) | runs on: the loops of this image wait for bits that read 0 |
| DMA_0 | memory to memory copy | not modelled ([B5](../../../SIL_BLOCKING.md#b5)) | **blocked** |
| LINFlexD_1 | UART text (PD9/PD12) | modelled; on QEMU `serial1` (the Rev. E1 board wires it to the LIN transceiver, which echoes) | pass: text captured |
| SIUL2 | red LED when done | modelled | not reached |
| SMPU_0, PBRIDGE_0 | bus setup | unimplemented slots, writes ignored | harmless |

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

- UART: "Before eDMA transmission, TCD0_SourceData reads Hello World … TCD0_Destination is empty." and nothing after.
- About 35 million reads of the DMA_0 slot in 3 s: the wait for the transfer to end.

### Pins and LEDs

| Signal | Changes in 3 s | Median time between changes | First changes (ms, level) |
| --- | --- | --- | --- |
| `led:D7-red` | 2 |  | 0.183 on, 0.183 off |
| `net:PD9` | 1 |  | 0.187 high |
| `net:SBC_LIN_TXL` | 1 |  | 0.187 high |

### UART

LINFlexD_1 (PD9/PD12, QEMU `serial1`), 144 bytes:

```text
Welcome to the XDEVKIT-MPC5744P eDMA code example!

Before eDMA transmission, TCD0_SourceData reads Hello World

TCD0_Destination is empty.
```

### CAN

No CAN interface was attached for this run (the example does not use CAN).

### Modules the model does not implement, as touched by the image

| Module (unimplemented-device slot) | Reads | Writes | Offsets |
| --- | --- | --- | --- |
| `dma_0` | 35153352 | 11717856 | 0x0, 0x18, 0x1e, 0x100, 0x101, 0x102, 0x103, 0x104 … |
| `mc_cgm` | 6 | 6 | 0x108, 0x128 |
| `mc_me` | 2 | 5 | 0x0, 0x4, 0x2c, 0x84, 0x11b |
| `pbridge_0` | 1 | 1 | 0x0 |
| `smpu_0` | 6 | 15 | 0x0, 0x400, 0x404, 0x408, 0x40c, 0x410, 0x414, 0x418 … |

Other model messages (`-d unimp,guest_errors`):

- `4x mpc5744p-cgm: register 0x… is stored but not modelled`

### Where the program was at the end

`main+0x34e` (PC 0x01002ece), after 93.8 s of host time.

## Blocking

- [B5: eDMA (DMA_0) and DMAMUX_0/1](../../../SIL_BLOCKING.md#b5)

## Reproduce

With the e200 QEMU fork's source tree in `$QEMU_SRC` and, for CAN, `vcan0` up:

```bash
python3 tests/sil_survey.py --qemu-src "$QEMU_SRC" --elf examples/system/eDMA_MPC5744P/eDMA_MPC5744P.elf --ms 3000 --stimulus stimulus.json --out result.json
```

`stimulus.json` is the table above in the runner's format, for example `{"steps": [{"t_ms": 1000, "drive": "part:SW1", "value": 1}]}`.
