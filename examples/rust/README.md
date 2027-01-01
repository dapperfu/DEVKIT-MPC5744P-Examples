# MPC5744P examples in Rust

The Rust versions of the 21 C examples in [`examples/`](..) outside
`applications/`, and of the `Buttons_Pot_CAN_MPC5744P` application. They are
sorted into the same categories as the C examples, and they behave the same
way. The crates they are built on are in [`rust/`](../../rust/README.md).

Each file starts with a description, and the serial examples use the OpenSDA
USB COM port at 19200 8N1.

## Building

From the repository root, `make rust` builds every example, and
`make rust-clean` removes the build output. From [`rust/`](../../rust/README.md)
the commands are `make` (every example into `out/`), `make <example>`,
`make list` (the example names) and `make flash EXAMPLE=<example>`. See
[`rust/README.md`](../../rust/README.md#building) for the toolchain.

## Examples

| Category | C example | Rust example | What it does |
| --- | --- | --- | --- |
| basics | `Hello_World` | `hello_world` | CLKOUT0 = IRC / 10 on PB6 |
| basics | `Hello_World_PLL` | `hello_world_pll` | PLL0 at 160 MHz as system clock, CLKOUT0 = PLL0 / 10 |
| basics | `Hello_World_PLL_Interrupt` | `hello_world_pll_interrupt` | three PIT channels and a software interrupt blink four LEDs |
| basics | `Hello_World_FreeRTOS` | `rgb_led_blink` | the red, green and blue LED blink at 0.5, 1 and 2 Hz, with the C example's timings; one PIT channel per LED in place of a FreeRTOS task, polled, no interrupts |
| analog | `ADC_MPC5744P` | `adc` | the potentiometer (ADC_1 channel 6) drives the RGB LED |
| analog | `SGEN_FlexPWM_MPC5744P` | `sgen_flexpwm` | sine wave on PD7, PWM pair with a sweeping duty cycle |
| analog | `TSENS_MPC5744P` | `tsens` | the two temperature sensors, with the test flash calibration |
| system | `eDMA_MPC5744P` | `edma` | software-started DMA copies a string and blinks the red LED |
| system | `LP_STOP_MPC5744P` | `lp_stop` | enters STOP0 and wakes up on the PIT |
| timers | `eTimer_MPC5744P` | `etimer` | eTimer_0 interrupts every second and toggles the red LED |
| timers | `eTimer_Freq_Measurement_MPC5744P` | `etimer_freq_measurement` | measures period, frequency, pulse widths and duty cycle on PA1 |
| safety | `FCCU_MPC5744P` | `fccu` | SW1 fakes a fault (ALARM, FAULT, SAFE mode), SW2 clears it |
| safety | `FLASH_ECC_Error_Injection_MPC5744P` | `flash_ecc_error_injection` | provokes a non-correctable or single-bit flash ECC error and reports it |
| safety | `SIUL_RegisterProtection_MPC5744P` | `siul_register_protection` | soft lock and hard lock of a SIUL2 register |
| safety | `XBIC_DMA_MPC5744P` | `xbic_dma` | crossbar integrity checker error injection on a DMA transfer |
| communication | `FlexCAN_MPC5744P` | `flexcan` | FlexCAN 2 sends "Hello" to itself in loop-back |
| communication | `LINFlexD_LIN_Master_MPC5744P` | `linflexd_lin_master` | LIN master: sends to ID 0x35, requests ID 0x15 |
| communication | `LINFlexD_LIN_Slave_MPC5744P` | `linflexd_lin_slave` | LIN slave: receives ID 0x35, answers ID 0x15 with "World" |
| communication | `LINFlexD_UART_MPC5744P` | `linflexd_uart` | register-level UART driver prints a test message |
| communication | `SPI_MPC5744P` | `spi` | DSPI_1 and DSPI_2 exchange a word (needs jumpers) |
| communication | `SPI_DMA_MPC5744P` | `spi_dma` | DMA feeds DSPI_1 and collects DSPI_2's bytes (needs jumpers) |
| applications | `Buttons_Pot_CAN_MPC5744P` | `buttons_pot_can` | buttons, potentiometer and RGB LED in CAN message 0x120 every 10 ms, and an XCP server on CAN (needs another CAN node) |

The examples are in the category directories here; `make list` in
[`rust/`](../../rust/README.md) prints their names. Each is declared as an
example of `devkit-mpc5744p` in [`rust/devkit-mpc5744p/Cargo.toml`](../../rust/devkit-mpc5744p/Cargo.toml).

`buttons_pot_can` is an application: no RTOS and no C code. Its XCP server
is the `xcp-server` crate of the
[xcp-tooling](https://github.com/dapperfu/xcp-tooling) repository, the Rust
counterpart of the C version's `xcp/xcp_core.c`; cargo fetches it at the
revision in [`rust/Cargo.toml`](../../rust/Cargo.toml), and the board crate re-exports it as
`devkit_mpc5744p::xcp`. Its CAN messages are those of the C example;
[`buttons_pot_can.dbc`](applications/buttons_pot_can.dbc) describes them, as
[`flexcan.dbc`](communication/flexcan.dbc) does for `flexcan`.
The XCP variables are declared with `#[measurement]` and have the C names in
the ELF file (`button1`, `potentiometer`, ...), each with a record in the
`xcp_symbols` section, so `xcp-a2l` of the same repository writes the A2L
file as for the C example:

```bash
make out/buttons_pot_can.a2l
```

The C example's QEMU test runs on the Rust image too:

```bash
python3 ../examples/applications/Buttons_Pot_CAN_MPC5744P/qemu_test.py --qemu /path/to/qemu-system-ppc --nm /opt/e200-toolchain/bin/powerpc-unknown-eabi-llvm-nm out/buttons_pot_can.elf
```

(run from `rust/`, where `out/` is.)
