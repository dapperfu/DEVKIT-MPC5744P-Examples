//! FLASH_ECC_Error_Injection: provokes a flash ECC error and reports it.
//!
//! Rust version of `Examples/MPC5744P/FLASH_ECC_Error_Injection_MPC5744P`
//! (`main.c`, `custom_handlers.S`, `uart.c`). With the system clock on PLL0
//! (200 MHz), the FCCU is set up to raise an alarm interrupt for the MEMU's
//! non-critical faults NCF[15..23]. On the USB COM port (19200 8N1):
//!
//! - '1' erases the large flash block 7 and programs its first doubleword
//!   twice with different data, which makes the ECC uncorrectable; reading it
//!   raises a machine check. The handler reports the MEMU entry
//!   ("non-correctable error at address 0x011C0000"), erases block 7 again
//!   and resumes after the faulting load.
//! - '2' does the same with data that differs in one bit, after enabling
//!   single-bit error reporting in the flash controller's UTest mode: the
//!   correctable error reaches the FCCU, whose alarm interrupt reports it.
//!
//! The FCCU alarm handler reports and clears the MEMU errors and all FCCU
//! non-critical faults.
//!
//! One difference from the C example: its `Vector.c` branches from the
//! machine check vector straight into `Machine_check_handler()`, a C
//! function, which then returns with `se_blr` into whatever the link register
//! held rather than with `se_rfmci`, so where it continues depends on how
//! the compiler laid out the interrupted function. Here the machine check
//! goes through the register save/restore and `se_rfmci` that
//! `custom_handlers.S` provides for this purpose (`IVOR1_Handler`, which
//! the C example's comments say to use), so execution resumes right after
//! the faulting load.

#![no_std]
#![no_main]

use core::cell::RefCell;
use core::sync::atomic::{AtomicU32, Ordering};

use critical_section::Mutex;
use devkit_mpc5744p::{entry, exception, hal, pac};
use hal::clock::{Cgm, Pll, Pll0Dividers, Source};
use hal::e200::register::{msr, spr};
use hal::flash::C55fmc;
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{Mode, ModeEntry};
use hal::serial::{BaudDivisor, Serial};
use pac::{interrupt, Interrupt};

/// FCCU non-critical fault key (`NCFK`).
const FCCU_NCFK_KEY: u32 = 0xAB34_98FE;
/// `CTRLK` key of OP1 (enter CONFIG).
const KEY_OP1: u32 = 0x9137_56AF;
/// `CTRLK` key of OP2 (enter NORMAL).
const KEY_OP2: u32 = 0x825A_132B;
/// `CTRL[OPS]`: operation successful.
const OPS_SUCCESSFUL: u8 = 0x3;

/// MEMU `ERR_FLAG` bits (`MPC5744P_MEMU_macros.h`).
const MEMU_ERR_FLAG_F_CE: u32 = 0x0000_1000;
const MEMU_ERR_FLAG_F_UCE: u32 = 0x0000_0800;
const MEMU_ERR_FLAG_PERRAM_ALL: u32 = 0x001F_0000;
const MEMU_ERR_FLAG_FLASH_ALL: u32 = 0x0000_1F00;
const MEMU_ERR_FLAG_SYSRAM_ALL: u32 = 0x0000_001F;
const MEMU_ERR_FLAG_FLASH_OVERFLOWS: u32 = 0x0000_0700;

/// The first word of large flash block 7 (0x011C0000 - 0x011FFFFF).
const L7_BLOCK: u32 = 0x011C_0000;
/// `SEL2` bit of large block 7.
const SEL2_L7: u32 = 0x0000_0080;

/// PLL0 at 200 MHz: RFDPHI1 10, RFDPHI 2, PREDIV 2, MFD 20.
const PLL0_200MHZ: Pll0Dividers = Pll0Dividers { rfdphi1: 10, rfdphi: 2, prediv: 2, mfd: 20 };
const _: () = assert!(PLL0_200MHZ.bits() == 0x5000_0000 | 0x0002_0000 | 0x0000_2000 | 0x0014);

/// `Hex_to_ASCII[]`.
const HEX_TO_ASCII: [u8; 16] = *b"0123456789ABCDEF";

/// `NCF_status[]`, written by the FCCU alarm handler.
static NCF_STATUS: [AtomicU32; 4] = [const { AtomicU32::new(0) }; 4];
/// `IVOR1_handler_pass_count` (debugging counter).
static IVOR1_HANDLER_PASS_COUNT: AtomicU32 = AtomicU32::new(0);
/// `noncritical_fault_count` (debugging counter).
static NONCRITICAL_FAULT_COUNT: AtomicU32 = AtomicU32::new(0);

/// What `main.c` reaches through globals: the UART, MEMU, the flash
/// controller and the FCCU.
///
/// The FCCU alarm handler takes it in a critical section. The machine check
/// handler cannot be masked, so it relies on the structure of `main`: the
/// only machine check source is the read in [`generate_error`], which runs
/// outside any borrow of this state.
struct Shared {
    serial: Serial<pac::LinflexD1>,
    memu: pac::Memu,
    fmc: C55fmc,
    fccu: pac::Fccu,
}

static SHARED: Mutex<RefCell<Option<Shared>>> = Mutex::new(RefCell::new(None));

fn with_shared<R>(f: impl FnOnce(&mut Shared) -> R) -> R {
    critical_section::with(|cs| f(SHARED.borrow_ref_mut(cs).as_mut().expect("shared state")))
}

/// `Sys_Init()`: PLL0 at 200 MHz as DRUN system clock, CLKOUT0 = PLL0.
fn sys_init(me: &mut ModeEntry, cgm: &mut Cgm, pll: &mut Pll) {
    let c = cgm.regs();
    c.ac6_sc().write(|w| w.set(Source::PLL0_PHI.bits())); // CLKOUT0 <- PLL0
    c.ac6_dc0().modify(|_, w| w.de().set_bit());
    c.ac6_dc0().modify(|_, w| w.div().set(0));
    me.regs().run_pc(0).modify(|_, w| w.drun().set_bit()); // peripherals run in DRUN
    me.regs().drun_mc().modify(|_, w| w.xoscon().set_bit()); // crystal on
    cgm.select_pll0_input(Source::XOSC);
    me.regs().drun_mc().modify(|_, w| w.pll0on().set_bit()); // PLL0 on in DRUN
    pll.regs().pll0cr().modify(|_, w| w.clkcfg().set(1)); // PLL0 bypass mode
    pll.set_pll0(PLL0_200MHZ);
    me.regs().drun_mc().modify(|_, w| w.sysclk().set(0x2)); // PLL0 as system clock
    cgm.regs().sc_dc0().modify(|_, w| w.div().set(0x3)); // system clock divider /4
    me.request(Mode::Drun);
    while !me.pll0_on() {}
    me.wait_transition();
    me.wait_mode(Mode::Drun);
}

/// Waits until the current FCCU operation has succeeded.
fn wait_fccu_op(fccu: &pac::fccu::RegisterBlock) {
    while fccu.ctrl().read().ops().bits() != OPS_SUCCESSFUL {}
}

/// `ClearNCF()`: clears every non-critical fault status register.
///
/// The C loop runs over `NCF_S[0..4]` although `MPC5744P.h` declares three,
/// so it also writes and reads offset 0x8C; that access is kept.
fn clear_ncf(fccu: &pac::fccu::RegisterBlock) {
    let ncf_s = fccu.ncf_s(0).as_ptr();
    for i in 0..4 {
        fccu.ncfk().write(|w| w.set(FCCU_NCFK_KEY));
        // SAFETY: NCF_S[0..3] and the word after them, as the C example.
        unsafe { ncf_s.add(i).write_volatile(0xFFFF_FFFF) };
        wait_fccu_op(fccu);
        let _ = unsafe { ncf_s.add(i).read_volatile() };
    }
}

/// `FCCU_Init()`: alarm with timeout for NCF[15..23] (the MEMU sources).
fn fccu_init(fccu: &pac::fccu::RegisterBlock) {
    clear_ncf(fccu);
    // CONFIG state (OP1).
    fccu.trans_lock().write(|w| w.set(0xBC));
    fccu.ctrlk().write(|w| w.set(KEY_OP1));
    fccu.ctrl().write(|w| w.set(0x1));
    wait_fccu_op(fccu);
    fccu.ncf_toe(0).write(|w| w.set(0xFFFF_FFFF)); // alarm timeout enable
    fccu.ncf_e(0).write(|w| w.set(0x00FF_8000)); // NCF[15]..NCF[23]
    fccu.irq_alarm_en(0).write(|w| w.set(0x00FF_8000));
    // NORMAL state (OP2).
    fccu.ctrlk().write(|w| w.set(KEY_OP2));
    fccu.ctrl().write(|w| w.set(0x2));
    wait_fccu_op(fccu);
}

/// Prints `data` as eight hex digits after "0x", then "\n\r".
fn print_address(s: &mut Shared, mut data: u32) {
    let mut data_ascii = [0u8; 9];
    s.serial.write_bytes(b"0x");
    for c in data_ascii.iter_mut().take(8) {
        *c = HEX_TO_ASCII[((data & 0xF000_0000) >> 28) as usize];
        data <<= 4;
    }
    s.serial.write_cstr(&data_ascii);
    s.serial.write_bytes(b"\n\r");
}

/// `Erase_L7_block()`.
fn erase_l7_block(s: &mut Shared) {
    s.fmc.unlock_all();
    // SAFETY: block 7 holds no code or data of this program.
    unsafe { s.fmc.erase_large_blocks(SEL2_L7, L7_BLOCK as *mut u32) };
    s.serial.write_bytes(b"L7 flash block erased (0x011C0000 - 0x011FFFFF) \r\n");
}

/// `MEMU_handler()`: reports flash ECC errors (fixing a non-correctable
/// one by erasing block 7) and clears all MEMU error flags.
fn memu_handler(s: &mut Shared) {
    let err_flag = s.memu.err_flag().read().bits();
    if err_flag & MEMU_ERR_FLAG_FLASH_ALL != 0 {
        s.serial.write_bytes(b"FLASH ECC error found\r\n");
        if err_flag & MEMU_ERR_FLAG_F_UCE != 0 && s.memu.flash_uncerr_sts().read().vld().bit() {
            let data = s.memu.flash_uncerr_addr().read().bits();
            s.serial.write_bytes(b"It is non-correctable error at address ");
            print_address(s, data);
            // Invalidate the entry, then remove the cause (Fix_2bit_error_FLASH_data).
            s.memu.flash_uncerr_sts().write(|w| w.set(0x8000_0000));
            erase_l7_block(s);
        }
        if err_flag & MEMU_ERR_FLAG_F_CE != 0 {
            for i in 0..20 {
                if s.memu.flash_cerr(i).sts().read().vld().bit() {
                    let data = s.memu.flash_cerr(i).addr().read().bits();
                    s.serial.write_bytes(b"It is correctable error at address ");
                    print_address(s, data);
                    s.memu.flash_cerr(i).sts().write(|w| w.set(0x8000_0000));
                    s.serial.write_bytes(b"Single bit errors ignored\r\n");
                }
            }
        }
        if err_flag & MEMU_ERR_FLAG_FLASH_OVERFLOWS != 0 {
            s.serial.write_bytes(b"Overflow!");
            loop {
                hal::e200::asm::nop();
            }
        }
    } else if err_flag & MEMU_ERR_FLAG_PERRAM_ALL != 0 {
        s.serial.write_bytes(b"Peripheral RAM ECC error found\r\n");
    } else if err_flag & MEMU_ERR_FLAG_SYSRAM_ALL != 0 {
        s.serial.write_bytes(b"System RAM ECC error found\r\n");
    }
    // Clear all MEMU error flags to stop the FCCU fault indication.
    s.memu.err_flag().write(|w| w.set(0xFFFF_FFFF));
}

/// `Generate_noncorrectable_FLASH_ECC_error()` (`second` = `0x00580000`,
/// `0`) and `Generate_1bit_FLASH_ECC_error()` (`0xFFFFFFFF`, `1`): erase block
/// 7, program its first doubleword with `first`, program it again with
/// `second`, then read it.
fn generate_error(first: [u32; 2], second: [u32; 2]) {
    with_shared(|s| {
        s.fmc.unlock_all();
        let l7 = L7_BLOCK as *mut u32;
        // SAFETY: block 7 holds no code or data of this program.
        unsafe {
            s.fmc.erase_large_blocks(SEL2_L7, l7);
            s.fmc.program_doubleword(l7, first);
            // Over-programming produces the ECC error.
            s.fmc.program_doubleword(l7, second);
        }
    });
    // Here the ECC is checked. Outside the critical section: an
    // uncorrectable error raises a machine check on this load.
    let test_read = unsafe { (L7_BLOCK as *const u32).read_volatile() };
    core::hint::black_box(test_read);
}

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();

    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    sys_init(&mut me, &mut cgm, &mut pll);

    // LINFlexD_1_Init(): divider for a 100 MHz clock.
    let pins = dp.siul2.split().pins;
    let serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(100_000_000, 19200));
    critical_section::with(|cs| {
        SHARED.borrow(cs).replace(Some(Shared {
            serial,
            memu: dp.memu,
            fmc: C55fmc::new(dp.c55fmc),
            fccu: dp.fccu,
        }));
    });
    with_shared(|s| s.serial.write_bytes(b"ECC error injection example\r\n"));

    // xcptn_xmpl(), then the FCCU alarm at priority 31.
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: the handlers use SHARED as described on `Shared`.
    unsafe { intc.init() };
    intc.set_psr(Interrupt::FCCU_ALRM, 0x801F);
    with_shared(|s| fccu_init(&s.fccu));
    // SetMSR_ME()
    // SAFETY: enables machine check interrupts, which MachineCheck handles.
    unsafe { msr::set(msr::Msr::ME) };

    let ch = with_shared(|s| {
        s.serial.write_bytes(
            b"\n\rPress '1' to generate noncorrectable error or '2' to generate 1-bit error.\n\r",
        );
        s.serial.read_byte()
    });

    match ch {
        b'1' => generate_error([0x0045_0000, 0x0000_0000], [0x0058_0000, 0x0000_0000]),
        b'2' => {
            // Enable single-bit ECC error reporting: enter UTest mode, set
            // SBCE, leave UTest mode.
            with_shared(|s| {
                let ut0 = s.fmc.regs().ut0();
                ut0.write(|w| w.set(0xF9F9_9999));
                ut0.modify(|_, w| w.sbce().set_bit());
                ut0.modify(|_, w| w.ute().clear_bit());
            });
            generate_error([0xFFFF_FFFF, 0x0000_0000], [0xFFFF_FFFF, 0x0000_0001]);
        }
        _ => with_shared(|s| s.serial.write_bytes(b"\n\rInvalid input! Reset system and try again.\n\r")),
    }

    with_shared(|s| s.serial.write_bytes(b"\n\rEnd of MPC5744P ECC error test.\n\r"));
    loop {}
}

/// `FCCU_Alarm_Interrupt()`: report the MEMU errors, read the non-critical
/// fault status (OP10), count, and clear every fault.
#[interrupt]
fn FCCU_ALRM() {
    with_shared(|s| {
        memu_handler(s);
        s.fccu.ctrl().write(|w| w.set(10));
        wait_fccu_op(&s.fccu);
        for (i, status) in NCF_STATUS.iter().enumerate().take(3) {
            status.store(s.fccu.ncf_s(i).read().bits(), Ordering::Relaxed);
        }
        NONCRITICAL_FAULT_COUNT.store(NONCRITICAL_FAULT_COUNT.load(Ordering::Relaxed).wrapping_add(1), Ordering::Relaxed);
        clear_ncf(&s.fccu);
    });
}

/// `Machine_check_handler()`: report the MEMU errors, return after the
/// faulting instruction and clear the syndrome.
#[exception]
fn MachineCheck() {
    with_shared(memu_handler);
    // Increment_MCSRR0_to_next_instruction() (AN4648): a VLE instruction is
    // 32 bits long when bits 0 and 3 of its first half word are 0 and 1.
    let pc = spr::mcsrr0();
    // SAFETY: MCSRR0 holds the address of the interrupted instruction.
    let opcode = unsafe { (pc as *const u16).read_volatile() };
    let length = if opcode & 0x9000 == 0x1000 { 4 } else { 2 };
    // SAFETY: the next instruction of the interrupted code.
    unsafe { spr::set_mcsrr0(pc + length) };
    // ClearMCSR(): write 0xFFFEFFFF (e_lis 0xFFFF; se_subi 1) to MCSR.
    // SAFETY: the syndrome has been handled.
    unsafe { spr::clear_mcsr(0xFFFF_0000 - 1) };
    IVOR1_HANDLER_PASS_COUNT.store(IVOR1_HANDLER_PASS_COUNT.load(Ordering::Relaxed).wrapping_add(1), Ordering::Relaxed);
}
