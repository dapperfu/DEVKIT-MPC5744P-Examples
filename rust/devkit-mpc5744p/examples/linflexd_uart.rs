//! LINFlexD_UART: prints a test message on the USB virtual COM port.
//!
//! Rust version of `examples/communication/LINFlexD_UART_MPC5744P` (`main.c`,
//! `linflexd_uart.c`, `gpio.c`, `mode_entry.c`). With the system clock at
//! 160 MHz, LINFlexD_1 (PD9/PD12, the OpenSDA COM port) is set up as a
//! 19200 Bd UART for an 80 MHz clock and sends `message_1`, including its
//! terminating NUL, as the C example does. Terminal: 19200 8N1.
//!
//! This example is itself a register-level UART driver, `linflexd_uart.c`,
//! which differs from the `hal::serial` driver the other examples use (it
//! does not wait for INIT mode, sets the pads last, and only waits for the
//! previous byte before sending the next), so it is reproduced here on the
//! PAC, for both LINFlexD instances as in the C file.

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Cgm, Pll};
use hal::gpio::{InputMux, Siul2Ext};
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};
use pac::linflex_d_0::RegisterBlock as LinflexD;

/// Data transmission complete flag of `UARTSR`.
const UART_DTFTFF: u32 = 0x0002;
/// Data reception complete flag of `UARTSR`.
const UART_DRFRFE: u32 = 0x0004;

/// One LINFlexD instance driven as in `linflexd_uart.c`.
struct Uart<'a> {
    regs: &'a LinflexD,
    /// `UARTFirstTransmitFlag_n`: no byte sent since the set-up.
    first_transmit: bool,
}

impl<'a> Uart<'a> {
    /// `initLINFlexD_n(MegaHertz, BaudRate)` without the pads.
    fn init(regs: &'a LinflexD, megahertz: u32, baud_rate: u32) -> Self {
        regs.lincr1().modify(|_, w| w.init().set_bit()); // initialisation mode
        regs.lincr1().modify(|_, w| w.sleep().clear_bit()); // exit sleep mode
        regs.uartcr().modify(|_, w| w.uart().set_bit()); // UART mode before its configuration
        regs.uartcr().write(|w| w.set(0x0033)); // Tx/Rx on, 8 data bits, no parity
        regs.uartsr().modify(|_, w| w.szf().set_bit()); // clear the zero flag
        regs.uartsr().modify(|_, w| w.drfrfe().set_bit()); // clear DRFRFE (W1C)
        let baud_rate = megahertz * 1_000_000 / baud_rate;
        let integer = baud_rate / 16;
        let fraction = baud_rate - integer * 16;
        regs.linibrr().write(|w| w.set(integer));
        regs.linfbrr().write(|w| w.set(fraction));
        regs.lincr1().modify(|_, w| w.init().clear_bit()); // exit initialisation mode
        Self { regs, first_transmit: true }
    }

    /// `txLINFlexD_n(Data)`: the first byte after the set-up is sent at once;
    /// later ones wait for the previous transmission and clear its flag.
    fn tx(&mut self, data: u8) {
        if self.first_transmit {
            self.first_transmit = false;
        } else {
            while !self.regs.uartsr().read().dtftff().bit() {}
            self.regs.uartsr().modify(|r, w| w.set(r.bits() & UART_DTFTFF));
        }
        self.regs.bdrl().modify(|_, w| w.data0().set(data));
    }

    /// `rxLINFlexD_n()`: waits for a byte and returns it.
    #[allow(dead_code)]
    fn rx(&mut self) -> u8 {
        while !self.regs.uartsr().read().drfrfe().bit() {}
        self.regs.uartsr().modify(|r, w| w.set(r.bits() & UART_DRFRFE));
        self.regs.bdrm().read().data4().bits()
    }

    /// `checkLINFlexD_n()`: whether a byte has been received.
    #[allow(dead_code)]
    fn check(&self) -> bool {
        self.regs.uartsr().read().drfrfe().bit()
    }

    /// `echoLINFlexD_n()`: sends back one received byte.
    #[allow(dead_code)]
    fn echo(&mut self) {
        let b = self.rx();
        self.tx(b);
    }
}

/// `message_1`, sent with its terminating NUL (`sizeof(message_1)`).
static MESSAGE_1: &[u8] =
    b"\n\rThis is the DEVKIT-MPC5744P UART test.  If you see this in your PC terminal, test was successful.\n\r\0";

/// `message_0` of the loop-back test.
#[allow(dead_code)]
static MESSAGE_0: &[u8] = b"Hello\0";

/// `testLINFlexD_1()`: sends `message_1`.
fn test_linflexd_1(uart: &mut Uart) {
    for &b in MESSAGE_1 {
        uart.tx(b);
    }
}

/// `testLINFlexD_0()`: sends `message_0` on LINFlexD_0 and reads each byte
/// back on LINFlexD_1; every match blinks the LED on PA0 five times.
#[allow(dead_code)]
fn test_linflexd_0(uart0: &mut Uart, uart1: &mut Uart, siul2: &pac::siul2::RegisterBlock) {
    let mut result = [0u8; 6];
    for (i, &c) in MESSAGE_0.iter().enumerate() {
        uart0.tx(c);
        result[i] = uart1.rx();
        if result[i] == c {
            siul2.gpdo(0).modify(|_, w| w.pdo().clear_bit());
            for _ in 0..5 {
                siul2.gpdo(0).modify(|r, w| w.pdo().bit(!r.pdo().bit()));
                hal::e200::asm::delay(50_000);
            }
        }
    }
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    // peri_clock_gating(): LINFlexD_1 follows RUN_PC[1].
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::LinflexD1, 1);

    // system160mhz()
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD10, |_| {});

    // initGPIO(): RGB LED off, SW1/SW2 inputs, test outputs PA9/PA10 low.
    let siul2 = dp.siul2.split();
    let pins = siul2.pins;
    let mut red = pins.pc11.into_gpio_output();
    red.set_high();
    let mut green = pins.pc12.into_gpio_output();
    green.set_high();
    let mut blue = pins.pc13.into_gpio_output();
    blue.set_high();
    let _sw1 = pins.pf12.into_gpio_input();
    let _sw2 = pins.pf13.into_gpio_input();
    let mut test1 = pins.pa9.into_gpio_output();
    test1.set_low();
    let mut test2 = pins.pa10.into_gpio_output();
    test2.set_low();

    // initLINFlexD_1(80, 19200), then its pads: PD9 LIN1_TXD, PD12 LIN1_RXD.
    let mut uart1 = Uart::init(&dp.linflex_d_1, 80, 19200);
    let _tx = pins.pd9.into_alternate::<2>();
    let _rx = pins.pd12.into_input();
    let mut imcr: InputMux = siul2.imcr;
    imcr.select(166, 2);

    test_linflexd_1(&mut uart1);

    loop {}
}

/// `initLINFlexD_0(MegaHertz, BaudRate)` with its pads (PB2 LIN0_TXD, PB3
/// LIN0_RXD), as in `linflexd_uart.c`.
#[allow(dead_code)]
fn init_linflexd_0<'a>(
    regs: &'a LinflexD,
    pb2: hal::gpio::PB2,
    pb3: hal::gpio::PB3,
    imcr: &mut InputMux,
    megahertz: u32,
    baud_rate: u32,
) -> Uart<'a> {
    let uart = Uart::init(regs, megahertz, baud_rate);
    let _tx = pb2.into_alternate::<1>();
    let _rx = pb3.into_input();
    imcr.select(165, 1);
    uart
}
