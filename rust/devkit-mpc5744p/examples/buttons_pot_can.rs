//! Buttons, potentiometer and RGB LED in a CAN message, with an XCP server
//! on CAN to read them.
//!
//! Rust version of `examples/applications/Buttons_Pot_CAN_MPC5744P`
//! (`main.c`, `buttons.c`, `adc.c`, `led.c`, `can.c`, `xcp_port.c`,
//! `mode_entry.c` and the XCP server in `xcp/`, which is
//! [`devkit_mpc5744p::xcp`] here). No C code and no RTOS: one main loop and
//! one interrupt.
//!
//! - SW1 (PF12) toggles the blue LED (PC13), SW2 (PF13) the red LED (PC11),
//!   once per press. The buttons are read every 10 ms and change state when
//!   two readings in a row agree.
//! - The potentiometer (ADC_1 channel 6, PE12, 12 bit) sets the brightness
//!   of the green LED (PC12): the top 8 bits of the result are the duty
//!   cycle of a software PWM, made by the interrupt of PIT_0 channel 0, 255
//!   times per 10 ms period. The period also is the 10 ms tick of the main
//!   loop.
//! - Every 10 ms the buttons, the potentiometer and the LEDs are sent in CAN
//!   message DEVKIT_IO (0x120, 4 bytes), which the C example's
//!   `Buttons_Pot_CAN_MPC5744P.dbc` describes: byte 0 bit 0 Button1, bit 1
//!   Button2, bit 2 LED_Blue, bit 3 LED_Red; bytes 1-2 Potentiometer, most
//!   significant byte first; byte 3 LED_Green_Duty.
//! - An XCP server (commands 0x7E0, responses and DAQ packets 0x7E1) lets an
//!   XCP master read the same values, by polling (SHORT_UPLOAD) or as DAQ
//!   lists on the event "10ms". The variables keep the C names (`button1`,
//!   `button2`, `led_blue`, `led_red`, `potentiometer`, `led_green_duty`) as
//!   symbols of the ELF file. The master may read and write the RAM and read
//!   the flash.
//!
//! CAN is FlexCAN_0 (PB0 TX, PB1 RX) on the board's transceiver, 500 kbit/s
//! from the 40 MHz oscillator, standard identifiers, polled. Another node
//! must be on the bus to acknowledge the frames. Without one the LEDs still
//! work; a frame that was not sent is replaced by the next one.
//!
//! The interrupt handler owns the PIT and the green LED and gives the main
//! loop the tick through an atomic counter; everything else belongs to the
//! main loop.

#![no_std]
#![no_main]

use core::cell::RefCell;
use core::sync::atomic::{AtomicU8, AtomicU32, Ordering};

use critical_section::Mutex;
use devkit_mpc5744p::{clocks, entry, hal, pac, xcp};
use hal::adc::{Adc, AdcClock};
use hal::can::{self, BitTiming};
use hal::clock::{Cgm, Divider, Pll, Source};
use hal::gpio::{Input, Output, Siul2Ext, PB0, PB1, PC11, PC12, PC13, PF12, PF13};
use hal::intc::{psr_core0, Intc};
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::pit::Pit;
use pac::{interrupt, Interrupt};

// ---- CAN messages (board.h) -------------------------------------------------

/// CAN message DEVKIT_IO: standard identifier, sent every 10 ms.
const CAN_ID_DEVKIT_IO: u16 = 0x120;
const CAN_DLC_DEVKIT_IO: usize = 4;
/// XCP master to this board.
const CAN_ID_XCP_CMD: u16 = 0x7E0;
/// XCP responses and DAQ packets from this board.
const CAN_ID_XCP_RES: u16 = 0x7E1;

// FlexCAN_0 message buffers. A transmit buffer belongs to one sender.
const CAN_MB_DEVKIT_IO: usize = 0;
const CAN_MB_XCP_TX: usize = 1;
const CAN_MB_XCP_RX: usize = 4;

const IO_BIT_SW1: u8 = 0x01;
const IO_BIT_SW2: u8 = 0x02;
const IO_BIT_LED_BLUE: u8 = 0x04;
const IO_BIT_LED_RED: u8 = 0x08;

// ---- The values the XCP master reads (main.c) -------------------------------

// The latest inputs and outputs, named as the signals of the DBC file and
// as in the C example, so that tools find them by name in the ELF file.
// Plain integers, written by the main loop only; the XCP server reads them
// from the main loop too.
#[allow(non_upper_case_globals)]
mod meas {
    /// SW1: 1 pressed
    #[unsafe(no_mangle)]
    pub static mut button1: u8 = 0;
    /// SW2: 1 pressed
    #[unsafe(no_mangle)]
    pub static mut button2: u8 = 0;
    /// 1 on
    #[unsafe(no_mangle)]
    pub static mut led_blue: u8 = 0;
    /// 1 on
    #[unsafe(no_mangle)]
    pub static mut led_red: u8 = 0;
    /// ADC1_AN6, 0..4095
    #[unsafe(no_mangle)]
    pub static mut potentiometer: u16 = 0;
    /// 0..255
    #[unsafe(no_mangle)]
    pub static mut led_green_duty: u8 = 0;
}

/// Stores a measurement value where the XCP master reads it.
macro_rules! publish {
    ($name:ident = $value:expr) => {
        // SAFETY: only the main loop writes the variable, and the XCP server
        // reads it byte by byte from the main loop.
        unsafe { (&raw mut meas::$name).write_volatile($value) }
    };
}

// ---- Buttons (buttons.c) ----------------------------------------------------

const BUTTON_SW1: usize = 0;
const BUTTON_SW2: usize = 1;
const BUTTON_COUNT: usize = 2;

/// The two user buttons, debounced. The pins read 1 while a button is
/// pressed.
struct Buttons {
    sw1: PF12<Input>,
    sw2: PF13<Input>,
    /// Previous sample.
    last: [bool; BUTTON_COUNT],
    /// Debounced state.
    down: [bool; BUTTON_COUNT],
    /// Went down in the latest sample.
    pressed: [bool; BUTTON_COUNT],
}

impl Buttons {
    /// `buttons_init()`: both pads GPIO inputs.
    fn new(sw1: PF12, sw2: PF13) -> Self {
        Self {
            sw1: sw1.into_gpio_input(),
            sw2: sw2.into_gpio_input(),
            last: [false; BUTTON_COUNT],
            down: [false; BUTTON_COUNT],
            pressed: [false; BUTTON_COUNT],
        }
    }

    /// `buttons_sample()`: reads both buttons. Called every 10 ms: a button
    /// changes state when two samples in a row agree.
    fn sample(&mut self) {
        let now = [self.sw1.is_high(), self.sw2.is_high()];
        for i in 0..BUTTON_COUNT {
            self.pressed[i] = false;
            if now[i] == self.last[i] && now[i] != self.down[i] {
                self.down[i] = now[i];
                self.pressed[i] = now[i];
            }
            self.last[i] = now[i];
        }
    }

    /// Whether the button is held down (debounced).
    fn is_down(&self, button: usize) -> bool {
        self.down[button]
    }

    /// True once for each press: in the sample in which the button went down.
    fn was_pressed(&self, button: usize) -> bool {
        self.pressed[button]
    }
}

// ---- Potentiometer (adc.c) --------------------------------------------------

/// Resolution of an ADC result.
const ADC_BITS: u32 = 12;
const ADC_MAX: u16 = 0x0FFF;

/// ADC analog clock: enabled, PLL0 PHI / 5 (`AC0_DC2.R = 0x80040000`).
const ADC_CLK_DIV: Divider = Divider::enabled(4);
const _: () = assert!(ADC_CLK_DIV.bits() == 0x8004_0000);

/// `adc_init()`: ADC_1 calibrated and converting channel 6 (PE12)
/// continuously, as in the ADC example.
fn adc_init(cgm: &mut Cgm, adc_1: pac::Adc1, pot: hal::gpio::PE12) -> Adc<pac::Adc1> {
    // ADC clock source PLL0 PHI, divided by 5.
    cgm.regs().ac0_sc().modify(|_, w| w.selctl().set(Source::PLL0_PHI.selctl()));
    cgm.regs().ac0_dc2().write(|w| w.set(ADC_CLK_DIV.bits()));

    let _pot = pot.into_analog(); // PE12: analog pad, ADC1_AN6
    let mut adc = Adc::new(adc_1);
    adc.enable_channel(6); // channel 6 in the normal chain
    let _calibrated = adc.calibrate(); // at half the ADC clock
    adc.start_scan(AdcClock::Full); // results overwrite, scan mode, start
    adc
}

/// `adc_read()`: the latest result, 0..=`ADC_MAX`.
fn adc_read(adc: &Adc<pac::Adc1>) -> u16 {
    adc.read(6) & ADC_MAX
}

/// The potentiometer has more resolution (12 bit) than the PWM of the green
/// LED (8 bit): keep the most significant bits, so that the whole turn of
/// the potentiometer is the whole brightness range.
fn duty_from_adc(raw: u16) -> u8 {
    (raw >> (ADC_BITS - 8)) as u8
}

// ---- RGB LED and the 10 ms tick (led.c) --------------------------------------

/// 8 bit duty cycle.
const LED_DUTY_MAX: u8 = 255;

/// The PIT counts the 40 MHz PBRIDGE clock (`system_160mhz` with divider 3).
const PIT_CLOCK_HZ: u32 = 40_000_000;
/// 255 PWM steps in each 10 ms period (100 Hz PWM).
const PWM_STEP_HZ: u32 = 100 * LED_DUTY_MAX as u32;
/// PIT counts per PWM step, rounded: 1569, so 25494 steps per second and 255
/// steps in 10.0 ms.
const PWM_STEP_COUNTS: u32 = (PIT_CLOCK_HZ + PWM_STEP_HZ / 2) / PWM_STEP_HZ;
const _: () = assert!(PWM_STEP_COUNTS == 1569);

const PIT0_PRIORITY: u8 = 10;
const _: () = assert!(Interrupt::PIT_0_CH0 as u16 == 226 && psr_core0(PIT0_PRIORITY) == 0x800A);

/// What the PWM interrupt owns.
struct Pwm {
    pit: Pit,
    /// Active low.
    green: PC12<Output>,
}

static PWM: Mutex<RefCell<Option<Pwm>>> = Mutex::new(RefCell::new(None));
/// Set by [`set_green_duty`], taken over by the interrupt at the start of a
/// PWM period.
static DUTY_NEXT: AtomicU8 = AtomicU8::new(0);
/// PWM periods so far.
static TICKS: AtomicU32 = AtomicU32::new(0);

/// The red and blue LEDs (active low), which the main loop switches.
struct Leds {
    red: PC11<Output>,
    blue: PC13<Output>,
}

impl Leds {
    /// `led_init()`: the three LEDs off, then PIT_0 channel 0 and its
    /// interrupt started. Interrupts must be enabled ([`Intc::init`]) for
    /// the PWM and the tick to run.
    fn new(mut red: PC11, mut green: PC12, mut blue: PC13, pit_0: pac::Pit0, intc: &mut Intc) -> Self {
        // Off before the pads become outputs.
        red.write_output(true);
        green.write_output(true);
        blue.write_output(true);
        let red = red.into_output();
        let green = green.into_output();
        let blue = blue.into_output();

        let mut pit = Pit::new(pit_0);
        // The handler finds the PIT and the LED in place: its interrupt
        // cannot be taken inside the critical section.
        critical_section::with(|cs| {
            pit.enable(); // before the PIT's other registers
            pit.freeze_in_debug(true); // timers stop while the debugger halts
            pit.set_load(0, PWM_STEP_COUNTS - 1);
            pit.listen(0); // interrupt on timeout
            intc.set_psr(Interrupt::PIT_0_CH0, psr_core0(PIT0_PRIORITY));
            pit.start(0);
            PWM.borrow(cs).replace(Some(Pwm { pit, green }));
        });

        Self { red, blue }
    }

    fn toggle_red(&mut self) {
        self.red.toggle();
    }

    fn toggle_blue(&mut self) {
        self.blue.toggle();
    }

    fn red_is_on(&self) -> bool {
        !self.red.is_set_high()
    }

    fn blue_is_on(&self) -> bool {
        !self.blue.is_set_high()
    }
}

/// `led_set_green_duty()`: brightness of the green LED, 0 off ..
/// `LED_DUTY_MAX` fully on, from the start of the next PWM period.
fn set_green_duty(duty: u8) {
    DUTY_NEXT.store(duty, Ordering::Relaxed);
}

/// `led_ticks()`: the number of PWM periods (10 ms each) since the PIT was
/// started; wraps around.
fn ticks() -> u32 {
    TICKS.load(Ordering::Relaxed)
}

/// `PIT0_isr()`, INTC vector 226: one PWM step. The green LED is on for the
/// first `duty` of the `LED_DUTY_MAX` steps of a period, so duty 0 is off and
/// duty 255 is on all the time.
#[interrupt]
fn PIT_0_CH0() {
    static mut STEP: u8 = 0; // 0 .. LED_DUTY_MAX - 1
    static mut DUTY: u8 = 0; // duty cycle of this period

    if *STEP == 0 {
        *DUTY = DUTY_NEXT.load(Ordering::Relaxed); // a new value never cuts a period
        // Only this handler writes the counter.
        TICKS.store(TICKS.load(Ordering::Relaxed).wrapping_add(1), Ordering::Relaxed);
    }
    let on = *STEP < *DUTY;
    *STEP += 1;
    if *STEP >= LED_DUTY_MAX {
        *STEP = 0;
    }

    critical_section::with(|cs| {
        if let Some(pwm) = PWM.borrow_ref_mut(cs).as_mut() {
            pwm.green.write_output(!on);
            pwm.pit.clear_flag(0); // TFLG.R = 1, write 1 to clear
        }
    });
}

// ---- FlexCAN_0 (can.c) ------------------------------------------------------

/// 500 kbit/s from the 40 MHz oscillator: 8 MHz time quanta, 16 per bit
/// (`CTRL1 = 0x04DB0086`), as in the FlexCAN example.
const TIMING: BitTiming = BitTiming { presdiv: 4, rjw: 3, pseg1: 3, pseg2: 3, smp: true, propseg: 6 };
const _: () = assert!(TIMING.bits() == 0x04DB_0086);
/// `MCR`: leave freeze mode with 64 message buffers.
const MCR_RUN_64MB: u32 = 0x0000_003F;
/// Global acceptance mask: every identifier bit must match.
const RXMGMASK: u32 = 0x1FFF_FFFF;

// Message buffer CODE values
const MB_RX_EMPTY: u32 = 0x4;
const MB_TX_INACTIVE: u32 = 0x8;
const MB_TX_DATA: u32 = 0xC;

/// The CODE of a message buffer's CS word.
const fn mb_code(cs: u32) -> u32 {
    (cs >> 24) & 0xF
}

/// The DLC of a message buffer's CS word.
const fn mb_dlc(cs: u32) -> usize {
    ((cs >> 16) & 0xF) as usize
}

/// A CS word: CODE and DLC, standard data frame.
const fn mb_cs(code: u32, dlc: usize) -> u32 {
    code << 24 | (dlc as u32) << 16
}

/// An ID word with a standard identifier.
const fn mb_id_std(id: u16) -> u32 {
    (id as u32 & 0x7FF) << 18
}

/// Number of frames replaced before they were sent (`can_tx_dropped`).
static CAN_TX_DROPPED: AtomicU32 = AtomicU32::new(0);

/// A frame of a transmit buffer was replaced before it was sent.
struct Replaced;

/// FlexCAN_0 on the bus, polled (no interrupts). The message buffers are
/// written as whole words, as `can.c` does, so this uses the registers
/// instead of the HAL's driver.
struct CanBus {
    can: pac::Can0,
}

impl CanBus {
    /// `can_init()`: frames with identifier `rx_id` are received.
    fn new(can: pac::Can0, tx: PB0, rx: PB1, rx_id: u16) -> Self {
        can.mcr().modify(|_, w| w.mdis().set_bit()); // off to select the clock source
        can.ctrl1().modify(|_, w| w.clksrc().clear_bit()); // oscillator clock, 40 MHz
        can.mcr().modify(|_, w| w.mdis().clear_bit()); // on, in freeze mode
        while !can.mcr().read().frzack().bit() {}
        can.ctrl1().write(|w| w.set(TIMING.bits()));

        for mb in 0..64 {
            can.mb(mb).cs().write(|w| w.set(0)); // all message buffers inactive
        }
        can.mb(CAN_MB_DEVKIT_IO).cs().write(|w| w.set(mb_cs(MB_TX_INACTIVE, 0)));
        can.mb(CAN_MB_XCP_TX).cs().write(|w| w.set(mb_cs(MB_TX_INACTIVE, 0)));

        can.mb(CAN_MB_XCP_RX).id().write(|w| w.set(mb_id_std(rx_id)));
        can.mb(CAN_MB_XCP_RX).cs().write(|w| w.set(mb_cs(MB_RX_EMPTY, 0)));
        can.rxmgmask().write(|w| w.set(RXMGMASK));

        // PB0: CAN0_TX (SSS 1, output, full drive); PB1: CAN0_RX (input,
        // IMCR[32] source 2).
        can::setup_pins::<pac::Can0, _, _>(tx, rx);

        can.mcr().write(|w| w.set(MCR_RUN_64MB));
        loop {
            let mcr = can.mcr().read();
            if !(mcr.frzack().bit() & mcr.notrdy().bit()) {
                break;
            }
        }
        Self { can }
    }

    /// `can_send()`: sends a data frame with up to 8 bytes from message
    /// buffer `mb`. If the previous frame of that buffer is still waiting to
    /// be sent (no other node on the bus acknowledges it), waits up to
    /// `wait_ticks` 10 ms ticks for it, then replaces it by this one;
    /// `wait_ticks` 0 replaces it at once.
    fn send(&mut self, mb: usize, id: u16, data: &[u8], wait_ticks: u32) -> Result<(), Replaced> {
        let start = ticks();
        let data = &data[..data.len().min(8)];
        let buf = self.can.mb(mb);
        let mut result = Ok(());

        while mb_code(buf.cs().read().bits()) == MB_TX_DATA {
            if ticks().wrapping_sub(start) >= wait_ticks {
                buf.cs().write(|w| w.set(mb_cs(MB_TX_INACTIVE, 0))); // give it up
                CAN_TX_DROPPED.store(CAN_TX_DROPPED.load(Ordering::Relaxed).wrapping_add(1), Ordering::Relaxed);
                result = Err(Replaced);
                break;
            }
        }

        self.can.iflag1().write(|w| w.set(1 << mb)); // clear the buffer's flag (w1c)
        buf.id().write(|w| w.set(mb_id_std(id)));
        for (i, &b) in data.iter().enumerate() {
            buf.data().b(i).write(|w| w.set(b));
        }
        buf.cs().write(|w| w.set(mb_cs(MB_TX_DATA, data.len()))); // send

        result
    }

    /// `can_receive()`: the data bytes and the length of the received frame,
    /// if there is one. Does not wait.
    fn receive(&mut self) -> Option<([u8; 8], usize)> {
        if self.can.iflag1().read().bits() & 1 << CAN_MB_XCP_RX == 0 {
            return None;
        }

        let buf = self.can.mb(CAN_MB_XCP_RX);
        let cs = buf.cs().read().bits(); // reading CS locks the buffer
        let dlc = mb_dlc(cs).min(8);
        let mut data = [0u8; 8];
        for (i, d) in data.iter_mut().enumerate().take(dlc) {
            *d = buf.data().b(i).read().bits();
        }
        let _ = self.can.timer().read().bits(); // reading TIMER unlocks it
        self.can.iflag1().write(|w| w.set(1 << CAN_MB_XCP_RX)); // clear the flag (w1c)

        Some((data, dlc))
    }
}

/// Packs message DEVKIT_IO; the layout is in the module documentation and
/// the DBC file.
fn pack_devkit_io(bits: u8, raw: u16, duty: u8) -> [u8; CAN_DLC_DEVKIT_IO] {
    let [msb, lsb] = raw.to_be_bytes(); // most significant byte first
    [bits, msb, lsb, duty]
}

// ---- XCP on CAN (xcp_port.c, xcp_cfg.h) --------------------------------------

/// What GET_ID returns: the C example's station identifier.
const XCP_STATION_ID: &str = "Buttons_Pot_CAN_MPC5744P";
/// The event channel of the main loop.
const XCP_EVENT_10MS: &str = "10ms";
/// The event channels: cycle time 10 in ASAM unit 6 (1 ms).
static XCP_EVENTS: [xcp::Event; 1] = [xcp::Event { name: XCP_EVENT_10MS, cycle: 10, unit: 6 }];

/// The DAQ pool of `xcp_cfg.h`: 2 DAQ lists, 16 ODTs, 64 ODT entries.
type XcpServer = xcp::Server<2, 16, 64>;

/// A response or DAQ packet waits this many 10 ms ticks for the one before
/// it to leave the message buffer. Only reached when no node acknowledges.
const XCP_TX_WAIT_TICKS: u32 = 2;

// Memory map of the linker script (mpc5744p-rt's link.x and link-ram.x)
const SRAM_BASE: u32 = 0x4000_0000;
const SRAM_SIZE: u32 = 384 * 1024;
const LOCAL_DMEM_BASE: u32 = 0x5080_0000;
const LOCAL_DMEM_SIZE: u32 = 64 * 1024;
const FLASH_BASE: u32 = 0x0100_0000;
const FLASH_SIZE: u32 = 2048 * 1024;

/// Whether `len` bytes at `addr` are inside the memory at `base`.
const fn in_range(addr: u32, len: u32, base: u32, size: u32) -> bool {
    addr >= base && len <= size && addr - base <= size - len
}

/// `xcp_mem_ok()`: the memory the master may access is the RAM (read and
/// write) and the flash (read). An address outside gets an error response in
/// place of a machine check exception.
const fn mem_ok(addr: u32, len: u32, write: bool) -> bool {
    in_range(addr, len, SRAM_BASE, SRAM_SIZE)
        || in_range(addr, len, LOCAL_DMEM_BASE, LOCAL_DMEM_SIZE)
        || (!write && in_range(addr, len, FLASH_BASE, FLASH_SIZE))
}

/// The XCP server's side of the CAN bus. The main loop sends DEVKIT_IO
/// through `can` as well.
struct XcpPort {
    can: CanBus,
    /// A packet could not be sent.
    tx_failed: bool,
}

impl xcp::Port for XcpPort {
    /// `xcp_can_tx()`: responses and DAQ packets share one message buffer and
    /// must all arrive, so each waits for the one before it.
    fn send(&mut self, packet: &[u8]) {
        if self.can.send(CAN_MB_XCP_TX, CAN_ID_XCP_RES, packet, XCP_TX_WAIT_TICKS).is_err() {
            self.tx_failed = true;
        }
    }

    /// `xcp_port_timestamp()`: microseconds, from the 10 ms tick.
    fn timestamp(&mut self) -> u32 {
        ticks().wrapping_mul(10_000)
    }

    fn read_allowed(&self, addr: u32, len: u32) -> bool {
        mem_ok(addr, len, false)
    }

    fn write_allowed(&self, addr: u32, len: u32) -> bool {
        mem_ok(addr, len, true)
    }
}

/// `xcp_port_poll()`: gives the server the command frame that arrived, if
/// any. The main loop calls it while it waits for its next 10 ms tick.
fn xcp_poll(server: &mut XcpServer, port: &mut XcpPort) {
    // The master is gone (nothing acknowledges): end the session, so that
    // DAQ packets no longer hold up the main loop.
    if port.tx_failed {
        port.tx_failed = false;
        server.disconnect();
    }

    if let Some((data, dlc)) = port.can.receive() {
        server.command(port, &data[..dlc]);
    }
}

// ---- main.c -----------------------------------------------------------------

#[entry]
fn main() -> ! {
    // In RAM, not on the 4 KiB stack: the DAQ pool is 0.6 KiB.
    static mut XCP: XcpServer = XcpServer::new(XCP_STATION_ID, &XCP_EVENTS);

    let dp = pac::Peripherals::take().unwrap();

    // xcptn_xmpl(): exception vectors, INTC, interrupts enabled.
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: the handler's data is in a critical-section mutex and atomics.
    unsafe { intc.init() };

    // peri_clock_gating(): the clocks of the peripherals in use, on in every
    // run mode. Takes effect at the mode transition below.
    let mut me = ModeEntry::new(dp.mc_me);
    me.set_run_pc(0, Modes::NONE);
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::Pit0, 1); // PWM and 10 ms tick
    me.set_run_config(Peripheral::Can0, 1);
    me.set_run_config(Peripheral::Adc1, 1);

    // system160mhz(): sysclk = 160 MHz, PBRIDGE = sysclk / 4.
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD10, |_| {});

    let pins = dp.siul2.split().pins;
    let mut buttons = Buttons::new(pins.pf12, pins.pf13);
    let adc = adc_init(&mut cgm, dp.adc_1, pins.pe12);
    // Starts the PWM interrupt and the 10 ms tick, which CanBus::send uses.
    let mut leds = Leds::new(pins.pc11, pins.pc12, pins.pc13, dp.pit_0, &mut intc);
    let can = CanBus::new(dp.can_0, pins.pb0, pins.pb1, CAN_ID_XCP_CMD);
    let mut port = XcpPort { can, tx_failed: false };
    let event_10ms = XCP.event_by_name(XCP_EVENT_10MS);

    let mut tick = ticks();
    loop {
        while ticks() == tick {
            // Until the next 10 ms tick: answer the XCP master.
            xcp_poll(XCP, &mut port);
        }
        tick = tick.wrapping_add(1);

        buttons.sample();
        if buttons.was_pressed(BUTTON_SW1) {
            leds.toggle_blue();
        }
        if buttons.was_pressed(BUTTON_SW2) {
            leds.toggle_red();
        }

        let raw = adc_read(&adc);
        let duty = duty_from_adc(raw);
        set_green_duty(duty);

        let sw1 = buttons.is_down(BUTTON_SW1);
        let sw2 = buttons.is_down(BUTTON_SW2);
        let blue = leds.blue_is_on();
        let red = leds.red_is_on();
        let mut bits = 0;
        if sw1 {
            bits |= IO_BIT_SW1;
        }
        if sw2 {
            bits |= IO_BIT_SW2;
        }
        if blue {
            bits |= IO_BIT_LED_BLUE;
        }
        if red {
            bits |= IO_BIT_LED_RED;
        }

        publish!(button1 = sw1 as u8);
        publish!(button2 = sw2 as u8);
        publish!(led_blue = blue as u8);
        publish!(led_red = red as u8);
        publish!(potentiometer = raw);
        publish!(led_green_duty = duty);

        // A frame that is still waiting is replaced at once.
        let _ = port.can.send(CAN_MB_DEVKIT_IO, CAN_ID_DEVKIT_IO, &pack_devkit_io(bits, raw, duty), 0);
        XCP.event(&mut port, event_10ms); // DAQ lists of the XCP master
    }
}
