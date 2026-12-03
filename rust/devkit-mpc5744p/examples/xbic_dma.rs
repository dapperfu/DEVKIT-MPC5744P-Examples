//! XBIC_DMA: an error injected by the crossbar integrity checker on a DMA
//! transfer to SRAM.
//!
//! Rust version of `Examples/MPC5744P/XBIC_DMA_MPC5744P` (`main.c`,
//! `uart.c`). The system runs from PLL0 in DRUN. The XBIC checks the
//! crossbar's master and slave sides against each other; here it is told to
//! XOR syndrome 0x0F into transfers between master 2 (DMA) and slave port 2
//! (SRAM). Each time a key is pressed on the USB COM port (19200 8N1), DMA
//! channel 0 is started by software to copy a word from 0x40000000 to
//! 0x40001000, and the error syndrome, master, slave and address the XBIC
//! recorded are printed.

#![no_std]
#![no_main]

use devkit_mpc5744p::{ascii, entry, hal, pac};
use hal::clock::{Cgm, Pll, Pll0Dividers, Source};
use hal::dma::Dma;
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{Mode, ModeEntry, Modes, Peripheral};
use hal::serial::{BaudDivisor, Instance, Serial};

/// PLL0 dividers of `Sys_Init()`: RFDPHI1 10, RFDPHI 2, PREDIV 2, MFD 20
/// (`PLL0DV.R = 0x50000000 | 0x00020000 | 0x00002000 | 0x0014`), PLL0 PHI =
/// 40 MHz * 20 / (2 * 2) = 200 MHz.
const PLL0_DV: Pll0Dividers = Pll0Dividers { rfdphi1: 10, rfdphi: 2, prediv: 2, mfd: 20 };
const _: () = assert!(PLL0_DV.bits() == 0x5000_0000 | 0x0002_0000 | 0x0000_2000 | 0x0014);

/// `XBIC.EIR`: inject on slave port 2 (SLV) for master 2 (MST) with
/// syndrome 0x0F (SYN).
const EIR_SLAVE2_MASTER2_SYN0F: u32 = 0x0000_220F;

static CONTINUE_MESSAGE: &[u8] = b"\n\rPress any key to continue...\n\r";
static NEWLINE: &[u8] = b".\n\r";

/// `Sys_Init()`: CLKOUT0 = PLL0, crystal and PLL0 on in DRUN, PLL0 as
/// system clock, peripheral bridge / 4, LINFlexD_1 in every mode, then the
/// DRUN transition.
fn sys_init(me: &mut ModeEntry, cgm: &mut Cgm, pll: &mut Pll) {
    let m = me.regs();
    let c = cgm.regs();
    // Clock out: PLL0, divider enabled, divide by 1.
    c.ac6_sc().write(|w| w.set(Source::PLL0_PHI.bits()));
    c.ac6_dc0().modify(|_, w| w.de().set_bit());
    c.ac6_dc0().modify(|_, w| w.div().set(0));
    // RUN_PC[0]: peripherals run in DRUN.
    m.run_pc(0).modify(|_, w| w.drun().set_bit());
    // Crystal oscillator on in DRUN, and connected to PLL0.
    m.drun_mc().modify(|_, w| w.xoscon().set_bit());
    c.ac3_sc().modify(|_, w| w.selctl().set_bit()); // AC3_SC.B.SELCTL = 1: XOSC
    m.drun_mc().modify(|_, w| w.pll0on().set_bit());
    // PLL0: CLKCFG = 1, then the dividers.
    pll.regs().pll0cr().modify(|_, w| w.clkcfg().set(1));
    pll.set_pll0(PLL0_DV);
    // PLL0 PHI as system clock; peripheral bridge clock / 4.
    m.drun_mc().modify(|_, w| w.sysclk().set(2));
    c.sc_dc0().modify(|_, w| w.div().set(3));
    // LINFlexD_1 follows RUN_PC[1], which runs in every mode.
    me.set_run_pc(1, Modes::ALL_RUN);
    me.set_run_config(Peripheral::LinflexD1, 1);
    // Re-enter DRUN; wait for PLL0, the end of the transition and DRUN.
    me.request(Mode::Drun);
    while !me.pll0_on() {}
    me.wait_transition();
    me.wait_mode(Mode::Drun);
}

/// `AIPS_0_Init()`: every master may use PBRIDGE_0, and no peripheral is
/// protected (`PACR[4]` is not implemented).
fn aips_0_init(aips: &pac::aips_0::RegisterBlock) {
    aips.mpra().write(|w| w.set(0x7777_7777));
    for n in [0, 1, 2, 3, 5, 6, 7] {
        aips.pacr(n).write(|w| w.set(0));
    }
    for n in 0..32 {
        aips.opacr(n).write(|w| w.set(0));
    }
}

/// `DMA_0_Init()`: channel 0 copies one 32-bit word from 0x40000000 to
/// 0x40001000 per major loop, started by software.
fn dma_0_init(dmamux: &pac::dmamux_0::RegisterBlock, dma: &mut Dma) {
    // No request source: clear ENBL and TRIG of the channel.
    dmamux.chcfg(0).modify(|_, w| w.enbl().clear_bit());
    dmamux.chcfg(0).modify(|_, w| w.trig().clear_bit());
    let regs = dma.regs();
    regs.erq().modify(|_, w| w.erq0().clear_bit());
    let tcd = regs.tcd(0);
    tcd.saddr().write(|w| w.set(0x4000_0000));
    tcd.attr().write(|w| w.set(0x0202)); // 32-bit reads and writes, no modulo
    tcd.nbytes().mlno().write(|w| w.set(0x4)); // 4 bytes per minor loop
    tcd.slast().write(|w| w.set(0));
    tcd.daddr().write(|w| w.set(0x4000_1000));
    tcd.citer().elinkno().write(|w| w.set(0x1)); // one major loop iteration
    tcd.dlastsga().write(|w| w.set(0x4));
    tcd.biter().elinkno().write(|w| w.set(0x1));
    dma.enable_request(0);
}

/// `XBIC_error_injection()`: check slave port 2 (SRAM) and master 2 (DMA),
/// then inject syndrome 0x0F on their transfers.
fn xbic_error_injection(xbic: &pac::xbic::RegisterBlock) {
    xbic.mcr().modify(|_, w| w.se2().set_bit());
    xbic.mcr().modify(|_, w| w.me2().set_bit());
    xbic.eir().write(|w| w.set(EIR_SLAVE2_MASTER2_SYN0F));
    xbic.eir().modify(|_, w| w.eie().set_bit());
}

fn print_hex<L: Instance>(serial: &mut Serial<L>, message: &[u8], value: u32) {
    let mut print_buffer = [0u8; 8];
    ascii::hex_word(value, &mut print_buffer);
    serial.write_bytes(message);
    serial.write_bytes(&print_buffer);
    serial.write_bytes(NEWLINE);
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    sys_init(&mut me, &mut cgm, &mut pll);
    aips_0_init(&dp.aips_0);
    let mut dma = Dma::new(dp.dma_0);
    dma_0_init(&dp.dmamux_0, &mut dma);

    // LINFlexD_1_Init(): divider for a 100 MHz clock (325 + 8/16).
    let pins = dp.siul2.split().pins;
    let mut serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(100_000_000, 19200));

    serial.write_bytes(
        b"\n\rWelcome to the XDEVKIT-MPC5744P XBIC code example! XBIC is the crossbar integrity checker, which \
          checks the consistency between signals on the master side and what comes out on the slave side,and \
          vice versa.\n\r",
    );
    serial.write_bytes(CONTINUE_MESSAGE);
    let _ = serial.read_byte();
    serial.write_bytes(
        b"\n\rDMA is configured to transfer PRAM to PRAM. XBIC is configured to inject an error for DMA-PRAM \
          communication. DMA is master 5 (M5) and PRAM is slave 2 (S2).\n\r",
    );

    let xbic = &dp.xbic;
    xbic_error_injection(xbic);

    loop {
        serial.write_bytes(b"\n\rDMA transfer of started.\n\r");
        // Start the transfer.
        dma.start(0);
        // What the XBIC recorded; ESR is read once per field, as in C.
        let syndrome = xbic.esr().read().bits() & 0x0000_00FF;
        let master = (((xbic.esr().read().bits() & 0x0000_0F00) >> 8) as u8).wrapping_add(b'0');
        let slave = (((xbic.esr().read().bits() & 0x0000_7000) >> 12) as u8).wrapping_add(b'0');
        let address = xbic.ear().read().bits();

        print_hex(&mut serial, b"\n\rAn error was detected. Syndrome 0x", syndrome);
        serial.write_bytes(b"\n\rThe master associated with the error is M");
        serial.write_bytes(&[master]);
        serial.write_bytes(NEWLINE);
        serial.write_bytes(b"\n\rThe slave associated with the error is S");
        serial.write_bytes(&[slave]);
        serial.write_bytes(NEWLINE);
        print_hex(&mut serial, b"\n\rThe error was encountered at address 0x", address);
        serial.write_bytes(CONTINUE_MESSAGE);
        let _ = serial.read_byte();
    }
}
