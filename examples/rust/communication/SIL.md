# SIL reports: Rust examples, communication

One section per image of [`examples/rust/communication`](.), run like the [C examples](../../).

## SIL report: flexcan

**Result: PASS.** FlexCAN_2 sends "Hello" to itself in loop-back, and the UART prints the received word.

### Run

- Image: `rust/out/flexcan.elf`, built by `make out/flexcan.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

- Red toggles in the idle loop at the end of the program.

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 32816 | 0.1761125 ms | 59.267 on, 106.175 off, 106.351 on, 106.352 off, 106.528 on … |

UART (LINFlexD_1, PD9):

```text
Welcome to the MPC5744P FlexCAN code example!
Before CAN transmission, RxDATA is empty.
After CAN transmission, RxData reads Hello.
MPC5744P CAN transmission test done.
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/flexcan.elf --ms 3000 --out result.json
```

## SIL report: linflexd_lin_master

**Result: PASS.** With the slave example on a second board, both frames are exchanged.

### Run

- Image: `rust/out/linflexd_lin_master.elf`, built by `make out/linflexd_lin_master.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

- A LIN frame needs both boards: [`tests/lin_pair.py`](../../../tests/lin_pair.py) runs the master and the slave with one bus between them. The master sends "Hello" and the slave has it; the master asks for a word and gets "World".

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P LIN Master code example!
The LIN Master receive buffer is 0x00000000.
Press any key to continue...
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/linflexd_lin_master.elf --ms 3000 --out result.json
```

```bash
python3 tests/lin_pair.py rust/out/linflexd_lin_master.elf rust/out/linflexd_lin_slave.elf 700
```

## SIL report: linflexd_lin_slave

**Result: PASS.** With the master example on a second board, both frames are exchanged.

### Run

- Image: `rust/out/linflexd_lin_slave.elf`, built by `make out/linflexd_lin_slave.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

- A LIN frame needs both boards: [`tests/lin_pair.py`](../../../tests/lin_pair.py) runs the master and the slave with one bus between them. The master sends "Hello" and the slave has it; the master asks for a word and gets "World".

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P LIN Slave code example!
No transfer has been made. The LIN slave receive buffer is 0x00000000.
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/linflexd_lin_slave.elf --ms 3000 --out result.json
```

```bash
python3 tests/lin_pair.py rust/out/linflexd_lin_master.elf rust/out/linflexd_lin_slave.elf 700
```

## SIL report: linflexd_uart

**Result: PASS.** The test message comes out of LINFlexD_1.

### Run

- Image: `rust/out/linflexd_uart.elf`, built by `make out/linflexd_uart.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 2 | 0.0000937 ms | 10.077 on, 10.077 off |
| `LED_GREEN` | 2 | 0.0000875 ms | 10.077 on, 10.077 off |
| `LED_BLUE` | 2 | 0.0000875 ms | 10.077 on, 10.078 off |

UART (LINFlexD_1, PD9):

```text
This is the DEVKIT-MPC5744P UART test.  If you see this in your PC terminal, test was successful.
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/linflexd_uart.elf --ms 3000 --out result.json
```

## SIL report: spi_dma

**Result: PASS.** With the wires of the example, DMA and SPI move the whole buffer: the receive buffer holds 0 to 255.

### Run

- Image: `rust/out/spi_dma.elf`, built by `make out/spi_dma.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 7000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095
- Wires: J1-12 to J5-3, J5-5 to J1-10, J1-8 to J5-1, J1-6 to J1-2
- Keys on the UART: `x` at 2000 ms, `x` at 4200 ms

### Observed

No LED or recorded pin changed.

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P SPI-DMA code example!
TransmitBuffer's contents are:
0x00010000, 0x00010001, 0x00010002, 0x00010003, 0x00010004, 0x00010005, 0x00010006, 0x00010007, 0x00010008, 0x … , 0x000100FD, 0x000100FE, 0x080100FF
Press any key to continue.
ReceiveBuffer's contents are:
0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x … , 0x00000000, 0x00000000, 0x00000000
Press any key to continue.
SPI has transferred.
ReceiveBuffer's contents are:
0x00000000, 0x00000001, 0x00000002, 0x00000003, 0x00000004, 0x00000005, 0x00000006, 0x00000007, 0x00000008, 0x … , 0x000000FD, 0x000000FE, 0x000000FF
End of MPC5744P SPI_DMA test.
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/spi_dma.elf --ms 7000 --wire J1-12=J5-3 --wire J5-5=J1-10 --wire J1-8=J5-1 --wire J1-6=J1-2 --key 2000=x --key 4200=x --out result.json
```

## SIL report: spi

**Result: PASS.** With the wires of the example, the master receives 0x1234 and the slave 0x5678.

### Run

- Image: `rust/out/spi.elf`, built by `make out/spi.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 1000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095
- Wires: J1-12 to J5-3, J5-5 to J1-10, J1-8 to J5-1, J1-6 to J1-2
- Keys on the UART: `x` at 300 ms, `x` at 600 ms

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PA5` | 5 | 142.181 ms | 10.093 high, 316.137 low, 316.168 high, 600.498 low, 600.53 high |
| `PA6` | 65 | 0.001 ms | 10.093 low, 316.137 high, 316.138 low, 316.139 high, 316.14 low … |

UART (LINFlexD_1, PD9):

```text
Welcome to the XDEVKIT-MPC5744P SPI transfer code example!
SPI has not yet transferred. SPI slave (SPI_2) sends 0x00001234 and SPI master (SPI_1) sends 0x00005678
RecDataMaster is 0x00000000.
RecDataSlave is 0x00000000.
Press any key to continue.
SPI transfer has happened.
RecDataMaster is 0x00001234.
RecDataSlave is 0x00005678.
Press any key to continue.
RecDataMaster is 0x00001234.
RecDataSlave is 0x00005678.
Press any key to continue.
```

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/spi.elf --ms 1000 --pins PA5,PA6 --wire J1-12=J5-3 --wire J5-5=J1-10 --wire J1-8=J5-1 --wire J1-6=J1-2 --key 300=x --key 600=x --out result.json
```
