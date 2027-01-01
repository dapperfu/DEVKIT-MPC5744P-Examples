# SIL reports: Rust examples, applications

One section per image of [`examples/rust/applications`](.), run like the [C examples](../../).

## SIL report: buttons_pot_can

**Result: PASS.** SW1 toggles blue, SW2 toggles red, the potentiometer dims green, and CAN 0x120 carries all of it every 10 ms.

### Run

- Image: `rust/out/buttons_pot_can.elf`, built by `make out/buttons_pot_can.elf` in `rust/`
- Emulator: e200-sim 0.1.2, board `DEVKIT-MPC5744P`, strict mode, instruction timing. It stops at everything it does not model, so a run to the end used nothing else.
- Length: 3000 ms of virtual time, on 2027-01-01, by [`tests/sil_survey.py`](../../../tests/sil_survey.py)
- Stimulus: 0 ms potentiometer at 0 of 4095, 1000 ms SW1 pressed, 1200 ms SW1 released, 1400 ms SW2 pressed, 1600 ms SW2 released, 1800 ms potentiometer at 4095 of 4095, 2000 ms CAN frame 0x123 `0102030405060708`, 2200 ms potentiometer at 2048 of 4095

### Observed

| Signal | Changes | Median gap | First changes (ms, level) |
| --- | ---: | ---: | --- |
| `LED_RED` | 1 | - | 1412.065 on |
| `LED_GREEN` | 158 | 5.021 ms | 1812.158 on, 2217.274 off, 2222.255 on, 2227.276 off, 2232.258 on … |
| `LED_BLUE` | 1 | - | 1011.97 on |

| CAN frame | Count | Median period | First data |
| --- | ---: | ---: | --- |
| `0x120` | 296 | 10.002 ms | `00000000` |

### Reproduce

With `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs) in `PATH` or `E200_SIM`, from the repository root:

```bash
python3 tests/sil_survey.py --elf rust/out/buttons_pot_can.elf --ms 3000 --out result.json
```
