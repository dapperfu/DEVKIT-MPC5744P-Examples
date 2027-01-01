# SIL reports: Rust examples, basics

One section per image of [`examples/rust/basics`](.), run like the [C examples](../../).

## SIL report: hello_world

**Result: PASS.** The red LED comes on and stays on, and PB6 (CLKOUT0) carries IRCOSC / 10 = 1.6 MHz.

### Run

- Image: `rust/out/hello_world.elf`, built by `make out/hello_world.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 14 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PB6` | 14528 | 0.0003125 ms | 9.461 unknown, 9.461 low, 9.461 high, 9.461 low, 9.462 high … |
| `LED_RED` | 1 | - | 9.46 on |

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/hello_world.elf --ms 14 --pins PB6 --step-us 200 --out result.json
```

## SIL report: hello_world_pll

**Result: PASS.** The red LED comes on, and PB6 (CLKOUT0) carries PLL0 / 10 = 16 MHz.

### Run

- Image: `rust/out/hello_world_pll.elf`, built by `make out/hello_world_pll.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 14 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PB6` | 125394 | 0.0000312 ms | 10.082 unknown, 10.082 low, 10.082 high, 10.082 low, 10.082 high … |
| `LED_RED` | 1 | - | 10.081 on |

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/hello_world_pll.elf --ms 14 --pins PB6 --step-us 200 --out result.json
```

## SIL report: hello_world_pll_interrupt

**Result: PASS.** Three PIT interrupts toggle red, green and blue every 1000, 500 and 250 ms, and the software interrupt toggles PA0.

### Run

- Image: `rust/out/hello_world_pll_interrupt.elf`, built by `make out/hello_world_pll_interrupt.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 9000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `PA0` | 4 | 3999.998 ms | 10.088 low, 10.089 high, 4010.095 low, 8010.093 high |
| `LED_RED` | 10 | 1000 ms | 10.088 on, 10.088 off, 1010.093 on, 2010.093 off, 3010.093 on … |
| `LED_GREEN` | 19 | 500 ms | 10.088 on, 10.088 off, 510.093 on, 1010.095 off, 1510.094 on … |
| `LED_BLUE` | 37 | 250 ms | 10.088 on, 10.088 off, 260.092 on, 510.092 off, 760.092 on … |

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/hello_world_pll_interrupt.elf --ms 9000 --pins PA0 --out result.json
```

## SIL report: rgb_led_blink

**Result: PASS.** Red, green and blue change every 1000, 500 and 250 ms.

### Run

- Image: `rust/out/rgb_led_blink.elf`, built by `make out/rgb_led_blink.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 3 | 1000.001 ms | 10.074 on, 1010.075 off, 2010.075 on |
| `LED_GREEN` | 6 | 500 ms | 10.074 on, 510.075 off, 1010.075 on, 1510.075 off, 2010.075 on … |
| `LED_BLUE` | 12 | 250 ms | 10.074 on, 260.075 off, 510.075 on, 760.075 off, 1010.075 on … |

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/rgb_led_blink.elf --ms 3000 --out result.json
```
