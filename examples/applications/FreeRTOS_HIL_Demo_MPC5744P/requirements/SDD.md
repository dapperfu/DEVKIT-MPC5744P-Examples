# Software design

## Layers

| Directory | Holds | Registers |
| --- | --- | --- |
| `src/` | `main.c` (clocks, tasks), interrupt vector table | yes |
| `firmware/drivers/` | One directory per peripheral. `pwm_math`, `capture_math` and `sent_frame` are the arithmetic, apart from the registers | yes, except these three |
| `firmware/application/` | Stimulus, measurements, test manager, CAN messages, waveforms, models, packets | no |
| `firmware/xcp/` | XCP server binding and DAQ budget | no |
| `firmware/freertos/` | Configuration and port | yes |

`main.c` and the vector table are in `src/` because the build system of this repository looks for them there. The FreeRTOS kernel, the XCP protocol core, the register header and the start-up code come from `../FreeRTOS_XCP_MPC5744P`.

## Time

- **Clock**: 40 MHz crystal, PLL0 at 160 MHz. `main()` works the system clock out from the PLL registers and stops with a red LED if it is not 160 MHz. STM and PIT run at 40 MHz.
- **1 ms base**: PIT_0 channel 0 notifies the stimulus task, then the measurement task. They do not use the kernel tick: two tasks due on every tick would leave no tick to suppress.
- **Tick**: a compare of STM_0 channel 0 at 1 kHz. Before the idle task sleeps, the compare moves to the next deadline of a task, and the core executes `wait`. Ticks are due at fixed counts of a counter that never stops, so sleeping does not shift them.
- **Lost wake-up**: an interrupt between enabling interrupts and `wait` would leave the core asleep until the one after it. The interrupt entry sees that return address and steps over the `wait`.

The core wakes at least every millisecond, for the PIT. `RTOS_TickIrqRate_Hz` shows the tick interrupts that are left, `RTOS_TicksSuppressed` the ticks that had none.

## Tasks

All stacks, control blocks and queues are static; the build has no heap.

| Task | Runs | Priority |
| --- | --- | --- |
| HIL_Stimulus | 1 ms (PIT) | 6 |
| HIL_Measurement | 1 ms (PIT) | 5 |
| XCP, CAN_Rx | on a message | 5 |
| CAN_Tx, HIL_FastModel | 10 ms | 4 |
| HIL_TestManager | 10 ms | 3 |
| UART | on data | 3 |
| HIL_SlowModel | 100 ms | 3 |
| LED | 10 ms | 2 |
| Diagnostics | 100 ms | 2 |
| Statistics | 1 s | 1 |

## Measuring without disturbing

- **Fault response**: HIL-PWM-005 masks interrupts from the fault until the outputs are low. Otherwise a task or an interrupt that runs in between counts as response time. The limit is therefore at most 900 µs: the 1 ms tasks must not miss a period.
- **Pull-downs of the capture inputs**: they keep an input without its wire from floating, but on ETC0, ETC2 and ETC4 they also load the signal to the RC filters. 10 to 80 µA through the 4 kΩ of the level translator is 0.04 to 0.32 V at a high level. They are off during the HIL-ADC tests and on at all other times, so outside these tests the ADC voltages read low by up to that much.

## Decisions that differ from the specification

| Specification | Here | Why |
| --- | --- | --- |
| CTU trigger by jumper J1-13 to J2-04 | FlexPWM_0 submodule 2 triggers CTU_0 inside the chip | J2-04 is PC14, CTU_0 EXT_TGR, an output. EXT_IN is only on PC13 (the blue LED) and PC15 (FlexRay) |
| PWM fault 3 on J2-11 | J5-08 (PD8) | J2-11 is PC5, the SPI clock of the PowerSBC |
| LEDs on J1 through 1 kΩ | Through a buffer | The six PWM pins are behind NTB0104 level translators, which hold a level through about 4 kΩ |
| RC filter 10 kΩ, 1 µF | 47 kΩ, 220 nF | The same time constant, a fifth of the load on the translator |
| Five Blink5 outputs, three looped back | PA5, PA6 and PA7, all looped back | PA3 and PA4 are now eTimer inputs; the six PWM outputs take over the LEDs |
| DAQ timestamp | None | It takes four of the eight bytes of a frame, and no float fits beside it. Put `Wave_Time_ms` in the list |
| ADC_0 and ADC_1 at once | One after the other | The data sheet guarantees no accuracy for two converters on a shared channel at the same time |
| Simulink model | C step functions | No MATLAB was available |
| Any CAN bit rate | 125, 250, 500 kbit/s | The rates that the 16-quanta bit timing divides into |
