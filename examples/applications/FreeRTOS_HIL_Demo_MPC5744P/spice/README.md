# SPICE model of the DEVKIT-MPC5744P and its HIL harness

A circuit model of the board (Rev. E1) and of the jumper harness of this example. What a pad drives reaches another pad only through the circuit: translators, wires, filters, transceivers.

Everything is Rust. [spice-rs](https://github.com/dapperfu/spice-rs) solves the circuit, and [e200-rs](https://github.com/dapperfu/e200-emu-rs) runs the firmware. Both are linked into one program, `devkit-spice`.

| Command | The pads are driven by | Use it for |
|---|---|---|
| `test` | Waveforms like those of the firmware | The circuit itself, and the 20 wiring faults |
| `cosim` | The firmware's ELF, on e200-rs | The closed loop |

## Run it

It needs Rust 1.90 or later. The first build downloads both simulators.

```bash
cargo run --release -- test
```

```bash
cargo run --release -- cosim --elf ../FreeRTOS_HIL_Demo_MPC5744P.elf --a2l ../FreeRTOS_HIL_Demo_MPC5744P.a2l --select 0x1
```

`test` takes about a minute on 8 cores. Names after it choose scenarios, `-v` shows every value, and `--keep DIR` saves each scenario as one netlist without includes and its waveforms as CSV.

`cosim` lets the firmware run its own tests and reads the results over XCP. Options:

| Option | Meaning |
|---|---|
| `--select 0x8` | Which tests: bit n is test n of `../host/hil_tests.py` |
| `--without A0` | Leave out wire A0 of `../hardware/harness.csv` |
| `--fault 'Rflt j5_1 0 1'` | Add a SPICE line, here a short of J5-1 to ground |
| `--pot 0.25` | Turn the potentiometer |
| `--csv FILE` | Save the logic analyzer channels, the fault outputs and the ADC pads |
| `--read HIL_GroundVoltage_V` | Print a variable of the A2L after the tests |
| `--write FAULT_ResponseLimit_us=400` | Set a calibration before the tests |
| `--whole` | Solve the board as one circuit: slow, to check the split below |
| `--quantum 20` | Microseconds between two exchanges of signals |

One second of the board takes about half a minute with the PWM outputs at 1, 2 and 4 kHz, and about two minutes with all six at 10 kHz. Choose tests with `--select`, and start several runs side by side.

To use a local copy of a simulator, add a `[patch]` section to `Cargo.toml`.

## Files

| File | Content |
|---|---|
| `devkit.cir` | The board: includes all below but the harness |
| `models/mcu.cir` | Pad driver, pulls, Schmitt input, ADC input |
| `models/parts.cir` | NTB0104, buffers, LEDs, wires, regulators, CAN and LIN transceivers |
| `board/*.cir` | Power and reset, translators, user peripherals, CAN/LIN/USB serial, headers |
| `mcu/pads.cir` | The pads and their control sources |
| `harness/hardware.cir` | The harness of `../hardware/harness.csv` |
| `harness/spec.toml`, `spec.cir` | The harness of the written specification, section 20 |
| `scenarios.toml` | What `test` runs and checks. F001 to F020 are the faults of the specification |
| `src/generate.rs` | Writes `mcu/pads.cir`, `board/connectors.cir` and `harness/*.cir` from their tables |
| `src/scenario.rs`, `stimulus.rs`, `measure.rs` | `test` |
| `src/cosim.rs`, `xcp.rs` | `cosim` |
| `src/split.rs`, `parts.rs` | Split the circuit for `cosim`, and run its parts |

After a change of `harness.csv`, `pinmux.csv`, `connectors.csv` or `spec.toml`, run `cargo run --release -- generate`. `generate --check` tells whether that is needed.

## How the loop is closed

Both simulators run in turns of one quantum, 20 us by default:

1. e200-rs runs the firmware and records every edge of its pads.
2. spice-rs runs the same time, with each edge at its own time on the pad's driver.
3. Where the input buffer of a pad crosses its threshold in the circuit, the MCU gets an edge one quantum later. The ADC pads get their voltage at the start of the next quantum.

Nothing depends on the time of the host, so the same run gives the same waveforms.

### Only what changes is solved

`cosim` cuts the circuit at its supplies, where large capacitors hold the voltage. This gives about 95 parts: one for the power supplies, one for each PWM channel with its translator, wire, LED and filter, and so on. Each has time steps of its own, and sleeps while no node moves by more than 0.2 uV in a quantum. An edge of one PWM channel costs nothing in the others.

The parts get the supply voltages, and the power circuit gets the mean supply current of the parts, one quantum late. A `--fault` line between two parts joins them.

Compared with `--whole` in HIL-PWM-001, all edges on the PWM pins are within 0.1 ns, and the ADC pads within 0.03 mV. It takes 5 s in place of 22 s there, and 15 s in place of 77 s with all six outputs at 10 kHz.

## Nodes

| Node | Meaning |
|---|---|
| `j1_5` | Header pin J1-5 |
| `pd10` | MCU side of pad PD10 |
| `g_pd10` | What the pad drives: 1 high, -1 low, 0 high impedance |
| `p_pd10` | Its weak pull: 1 up, -1 down, 0 none |
| `q_pa0` | What the input buffer of PA0 reads: 1 V high, 0 V low |
| `cs_pb9` | Sampling capacitor of the ADC input PB9 |
| `sw_a0` | Wire A0 of the harness: 1 V closed, 0 V open |
| `host_can0_txd`, `host_rxd`, ... | The PC's end of CAN and USB serial |

Sources have the name of their node with a `V` before it (`Vg_pd10`).

## The two harnesses differ

This firmware does not use the harness of the specification. The model has both; `cosim` uses the first.

| | `hardware` | `spec` |
|---|---|---|
| Wires | Direct | 1 kohm in series |
| RC filters | 47 kohm, 220 nF, straight from the header | Buffer, 10 kohm, 1 uF |
| GPIO loop 2 | PA7 to PA12 (J6-19) | PA7 to PA8 (J1-12) |
| PA8 | Grounded: arms the stimuli | Input of GPIO loop 2 |
| PWM fault 3 | PF10 to PD8 (J5-8) | PF10 to PC5 (J2-11) |
| CTU external trigger | None | PWM A2 to PC14 (J2-4) |
| Ground sense | With a 10 kohm pull-up | Without: an open wire floats |

Do not build fault 3 of the specification on a board whose PowerSBC is in use: PC5 is the SPI clock of the PowerSBC.

## What the numbers rest on

- **Schematic SCH-29333 Rev. E1:** connections, resistors, capacitors, jumper defaults.
- **MPC5744P data sheet Rev. 6.1:** input thresholds and hysteresis, weak pulls, pad impedance, ADC input network, low-voltage reset thresholds.
- **NTB0104 data sheet Rev. 4.1:** 4 kohm static output, 50 ohm during edges, thresholds.
- **SN65HVD230 data sheet:** receiver thresholds, recessive level, delays. The PowerSBC's CAN driver is the same model at 5 V.
- **Estimates:** LED curves, regulator drop-out and start-up, the load of the MCU core, the time-out and threshold of the reset supervisor, the length of the NTB0104's edge pulse, wire and cable parasitics, the 1 Mohm and 10 pF of the analyzer.

Nothing has been compared with a real board yet.

## Tests that fail here, and why

These follow from the circuit or the firmware, not from the coupling.

- **HIL-ADC-004, HIL-ADC-001 and HIL-ADC-006**: up to 0.19 V off at full scale, 0.075 V allowed. The weak pull-down of the eTimer input (modelled as 73 kohm) loads the 4 kohm output of the NTB0104, so a steady high level is 3.115 V. The data sheet allows 10 to 80 uA for the pull, which is 0.04 to 0.32 V. With `--write ADC_Vio_V=3.115` all three pass.
- **HIL-PWM-005**: 182 us, 50 us allowed. The outputs are off within one quantum of the fault. The test task measures the time itself, and the 1 ms stimulus and measurement tasks interrupt it. With `--write FAULT_ResponseLimit_us=400` it passes.

## Limits

- The regulators are averaged: no ripple, and no current limit.
- FlexRay is only the load of its pads. The PowerSBC has no SPI, watchdog or fail-safe logic.
- Edges arrive one quantum late, each with its own delay through the circuit. Frequency and duty cycle are not affected, but response times are. `cosim` therefore adds two quanta to `FAULT_ResponseLimit_us` before the tests.
- Whether a pad is an output, and its weak pull, is exchanged once for each quantum. The edges of an output have their exact times.
- e200-rs has CAN frames but no CAN bits at the pads, and no model of SENT. Only `test` runs those circuits, and `cosim` leaves out the CAN, LIN and USB serial circuits and the unused translators.
- A reset or brown-out in the circuit does not reset the MCU in `cosim`.
- An ADC reading is the voltage at the pad against `VDD_AREF`. Noise, gain and offset errors of the converter are not modelled.
- The schematic contradicts itself on J43 to J45: its drawing puts the default shunts on the USB supply, its note on the PowerSBC. The model follows the drawing; `sbc_sel=1` in `board/power.cir` selects the other.
