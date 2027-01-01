# FreeRTOS_HIL_Demo_MPC5744P

The DEVKIT-MPC5744P tests its own peripherals at the pins. It makes PWM, GPIO, SENT, fault, UART and CAN signals, reads them back through jumper wires, judges 26 tests, and shows every value on CAN and XCP. A program on a Linux PC adds tests of its own, so the board does not only vouch for itself.

**State: it passes on e200-rs, the emulator of the board. It has never run on a board.** See [What is not verified](#what-is-not-verified) before you wire anything.

- FreeRTOS at 160 MHz, static allocation only, tickless idle
- Six FlexPWM outputs on three carriers ("Blink6"), each captured by an eTimer channel
- Three PWM signals through RC filters into ADC_0 and ADC_1; CTU-triggered conversions
- Sine, square and sawtooth on CAN 0x03A, 0x03B and 0x03C every 10 ms
- FlexCAN_0 and FlexCAN_1 at 500 kbit/s, two UARTs, XCP with ten DAQ events

## Try it without a board

```bash
make && make a2l
```

```bash
make test-sil
```

Six emulated boards run side by side for about 30 seconds. This needs `e200-sim` of [e200-rs](https://github.com/dapperfu/e200-emu-rs), in `PATH` or named by the variable `E200_SIM`. `make test-unit` needs only Python 3.11 and a C compiler. The results are in [SIL.md](SIL.md).

To see tests fail, leave out a wire: `python3 sil/run_sil.py --elf *.elf --a2l *.a2l --part 2 --without A3`.

## Wiring

For Rev. E and E1 boards only. [`hardware/harness.csv`](hardware/harness.csv) has every wire, [`hardware/pinmux.csv`](hardware/pinmux.csv) every pin, [`hardware/bom.csv`](hardware/bom.csv) the parts.

```mermaid
flowchart LR
  PWM["FlexPWM_0<br>six outputs, J1 odd row"] -->|A0 to A5| ETC["eTimer_0<br>ETC0 to ETC5"]
  PWM -->|D1 to D3, RC filters| ADC["ADC_0 and ADC_1<br>AN11 to AN13"]
  PWM -.->|inside the chip| CTU[CTU_0] --> ADC
  GO["GPIO PA5, PA6, PA7"] -->|C1 to C3| GI["SIUL2 interrupts"]
  FO["GPIO PF7, PF11, PF10"] -->|H1 to H3| FI["FlexPWM_0 faults"]
  SO["GPIO PF4, PF5, PF6"] -->|G1 to G3| SI["SENT receivers"]
  U1["LINFlexD_1 TX"] -->|F1| U2["LINFlexD_1 RX"]
```

Before power-on:

1. Set the supply of all header level translators to 3.3 V, and the ADC reference to 3.3 V.
2. Connect 12 V. The on-board CAN and LIN transceivers need it.
3. **Do not connect LEDs straight to the PWM pins.** All six are behind NTB0104 level translators, which hold a level through about 4 kΩ; an LED drags it down. Use a 74HC244 at 3.3 V (or a 2N7000 each) and 1 kΩ per LED. The tests do not need the LEDs.
4. Keep J5-5, J1-2 and J1-4 free of anything that pulls them up at reset: PA2, PA3 and PA4 are boot pins.
5. Put in the strap J1-12 to J2-13 last. It arms the outputs. Pulling it stops all of them within 10 ms.

Basic checks work with fewer wires: a test fails alone when its wire is missing, and `--select` chooses tests.

## Run it on the board

```bash
make flash
```

The RGB LED is green when the tests pass, red after a failure; blue shows communication. SW1 starts the tests, SW2 clears the results. From the PC, with `can0` on P111 and `can1` on the external transceiver:

```bash
sudo ip link set can0 up type can bitrate 500000
```

```bash
make test-hil CAN0=can0 CAN1=can1 UART=/dev/ttyACM0
```

`CAN1=none` or `UART=none` leaves that part out. `make test-hil-endurance HOURS=24` repeats everything for a day. Reports go to `reports/`.

| Tool | Does |
| --- | --- |
| `host/can_monitor.py can0` | decodes all messages |
| `host/xcp_measure.py --a2l ... read HIL_State` | reads, writes and records variables |
| `host/uart_test.py /dev/ttyACM0` | sends packets to the UART |
| `host/waveform_plot.py can0` | plots the three waves (needs matplotlib) |

They use the Python standard library only. [`FreeRTOS_HIL_Demo_MPC5744P.dbc`](FreeRTOS_HIL_Demo_MPC5744P.dbc) and the A2L file work with any other tool; `make dbc` writes the DBC from `host/make_dbc.py`.

## Things to change over XCP

[`firmware/application/calibration.c`](firmware/application/calibration.c) describes all parameters. Good ones to begin with:

| Parameter | Effect |
| --- | --- |
| `Blink6_Mode` | 0 off, 1 steady PWM, 2 visible blinking, 3 brightness follows the waves |
| `Blink6_Duty_pct[6]`, `Blink6_Frequency_Hz[3]` | PWM |
| `Wave_Sine_Frequency_Hz` and the other `Wave_` parameters | waveforms |
| `LED_RGB_Enable` | 0 turns the three on-board LEDs off |
| `CAN1_WaveEnable` | waveforms on the second bus too |
| `HIL_Command` | 1 start, 2 stop, 3 clear, 4 apply new CAN and UART settings |

`RTOS_TickIrqRate_Hz` shows the tickless idle at work: about 250 tick interrupts a second are left of 1000.

DAQ packets carry no timestamp, as it would take half of each frame. Measure `Wave_Time_ms` along with the rest. The 64-bit counters do not fit in a frame; read them by polling.

## What is not verified

- **Anything electrical.** Level translators, RC filters, ADC accuracy, rise times and fault response need a board. The thresholds are estimates.
- **SENT.** e200-rs has no SENT receiver, so HIL-SENT-001 and -002 have never run with a signal. Software makes the pulses; check them with a logic analyzer.
- **Timing.** The times of e200-rs repeat exactly, but they are not those of the chip.
- **The GCC build.** Only the LLVM build was made, with make and with CMake.
- **Endurance.** No run of an hour or a day has been made.

## More

[Requirements](requirements/SRS.md), [design and departures from the specification](requirements/SDD.md), [test description](requirements/STD.md), [traceability](requirements/traceability.csv). The FreeRTOS kernel, the XCP server and the start-up code are used from [`../FreeRTOS_XCP_MPC5744P`](../FreeRTOS_XCP_MPC5744P).
