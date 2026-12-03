//! SIUL_RegisterProtection: soft lock and hard lock of a SIUL2 register.
//!
//! Rust version of `Examples/MPC5744P/SIUL_RegisterProtection_MPC5744P`
//! (`main.c`, `uart.c`, `mode_entry.c`). With the system clock at 160 MHz it
//! walks through the SIUL2 register protection on `SIUL2_IFER0`, printing
//! each step on the USB COM port (19200 8N1) and waiting for a key between
//! the three parts:
//!
//! 1. soft lock: writing through the protection mirror `SIUL2_REGLOCK`
//!    sets the value and locks it, so later writes are ignored
//! 2. clearing the soft lock through `SIUL2_LOCKBITS.SSLB[14]` (IFER0 is at
//!    SIUL2 offset 0x38, and each SSLB byte covers 4 registers)
//! 3. hard lock: `SIUL2_GLOBALLOCK.GCR[HLB]` freezes the lock bits until
//!    reset, so the lock can no longer be cleared
//!
//! As the C example says, on cut 2 and later silicon the writes to locked
//! registers raise a machine check instead of being ignored. Like the C
//! example, this program has no machine check handler, so it then stays in
//! the machine check vector.

#![no_std]
#![no_main]

use devkit_mpc5744p::{clocks, entry, hal, pac};
use hal::clock::{Cgm, Pll};
use hal::gpio::Siul2Ext;
use hal::intc::Intc;
use hal::mode::{ModeEntry, Modes, Peripheral};
use hal::serial::{BaudDivisor, Serial};

static CONTINUE_MESSAGE: &[u8] = b"\n\rPress any key to continue.\n\r";

/// `SSLB` value that clears the soft locks of the 4 registers it covers:
/// write enables WE0..3 set, soft lock bits SLB0..3 cleared.
const SSLB_UNLOCK: u8 = 0xF0;
/// The `SSLB` byte of `IFER0`: its SIUL2 offset 0x38 (56) / 4.
const IFER0_SSLB: usize = 0x38 / 4;

#[entry]
fn main() -> ! {
    let dp = pac::Peripherals::take().unwrap();
    let mut i: u32 = 0;

    // xcptn_xmpl()
    let mut intc = Intc::new(dp.intc_0);
    // SAFETY: no interrupt source is enabled and no data is shared.
    unsafe { intc.init() };

    // system160mhz(), whose PLL_160MHz() also lets LINFlexD_1 run in all
    // modes (RUN_PC[1], PCTL91) before the transition.
    let mut me = ModeEntry::new(dp.mc_me);
    let mut cgm = Cgm::new(dp.mc_cgm);
    let mut pll = Pll::new(dp.plldig);
    clocks::system_160mhz(&mut me, &mut cgm, &mut pll, 3, clocks::PLL1_MFD5, |me| {
        me.set_run_pc(1, Modes::ALL_RUN);
        me.set_run_config(Peripheral::LinflexD1, 1);
    });

    // LINFlexD_1_Init(): 19200 Bd from 80 MHz on PD9/PD12.
    let siul2_parts = dp.siul2.split();
    let pins = siul2_parts.pins;
    let mut serial = Serial::new(dp.linflex_d_1, pins.pd9, pins.pd12, BaudDivisor::new(80_000_000, 19200));

    // The register under test and its protection areas.
    let ifer0 = siul2_parts.eirq.regs().ifer0();
    let reglock_ifer0 = dp.siul2_reglock.ifer0();
    let sslb = dp.siul2_lockbits.sslb(IFER0_SSLB);
    let gcr = dp.siul2_globallock.gcr();

    serial.write_bytes(b"\n\rWelcome to the XDEVKIT-MPC5744P SIUL register protection code example!\n\r");
    serial.write_bytes(
        b"\n\rSIUL2 register lock is achieved by writing to registers in specific memory locations. \
          Parallel SIUL2 register types have been declared in main.c and assigned to these specific memory \
          locations to simplify writing to these memory locations.  The lock-bits registers have their own \
          unique bit assignments. These are also declared in main.c.\n\r",
    );
    serial.write_bytes(CONTINUE_MESSAGE);
    let _ = serial.read_byte();

    // Soft lock.
    serial.write_bytes(
        b"\n\rThe register SIUL2_IFER0 is softlocked with the value 0x11111111 by writing to the register \
          SIUL2_REGLOCK_IFER0. This register mirrors SIUL2_IFER0.\n\r",
    );
    reglock_ifer0.write(|w| w.set(0x1111_1111)); // write through the mirror and lock
    serial.write_bytes(b"\n\rAttempt is made to write 0x22222222 to SIUL2_IFER0.\n\r");
    ifer0.write(|w| w.set(0x2222_2222)); // attempt to modify
    serial.write_bytes(b"\n\rAttempt is also made to write 0x33333333 to SIUL2_REGLOCK_IFER0.\n\r");
    reglock_ifer0.write(|w| w.set(0x3333_3333)); // attempt to modify and lock
    if ifer0.read().bits() == 0x1111_1111 {
        // LockedRegisterUnchanged
        serial.write_bytes(
            b"\n\rAfter softlock, an attempted write of 0x22222222 to SIUL2_IFER0 and of 0x33333333 to \
              SIUL2_REGLOCK_IFER0 do not affect the registers. SIUL2_IFER0 stays 0x11111111.\n\r",
        );
    }
    serial.write_bytes(CONTINUE_MESSAGE);
    let _ = serial.read_byte();

    // Clear the soft lock.
    serial.write_bytes(
        b"\n\rClear the softlock by writing to SIUL2_LOCKBITS_SSLB14[WE0]. Setting this writes to the \
          corresponding SIUL2_LOCKBITS_SSLB14[SLB0] bit. SIUL2_IFER0 has SIUL2 module offset 0x38 (56d). Each \
          SIUL2_LOCKBITS_SSLBn register handles 4 SIUL2 registers. So SSLB index is 56/14 = 14, hence \
          SIUL2_LOCKBITS_SSLB14.\n\r",
    );
    sslb.write(|w| w.set(SSLB_UNLOCK)); // unprotect IFER0
    serial.write_bytes(b"\n\rWrite the value 0x44444444 directly to SIUL2_IFER0.\n\r");
    ifer0.write(|w| w.set(0x4444_4444));
    if ifer0.read().bits() == 0x4444_4444 {
        // UnlockedRegisterChanged
        serial.write_bytes(
            b"\n\rNow that softlock has been cleared, SIUL2_IFER0 is again responsive to write requests. \
              SIUL2_IFER0 now contains 0x44444444.\n\r",
        );
    }
    serial.write_bytes(CONTINUE_MESSAGE);
    let _ = serial.read_byte();

    // Write protect the lock bits (hard lock).
    serial.write_bytes(
        b"\n\rNow attempt to hardlock SIUL2_IFER0. First softlock SIUL2_IFER0 with the value 0x55555555.\n\r",
    );
    reglock_ifer0.write(|w| w.set(0x5555_5555)); // soft lock with a new value
    serial.write_bytes(
        b"\n\rHardlock all register protection registers by setting SIUL2_GLOBALLOCK_GCR[HLB]. This bit can \
          only be cleared by a system reset.\n\r",
    );
    gcr.modify(|_, w| w.hlb().set_bit()); // protect every lock bit
    serial.write_bytes(
        b"\n\rAttempt to clear the softlock on SIUL2_IFER0, then write 0x66666666 directly to SIUL2_IFER0 and \
          through SIUL2_REGLOCK_IFER0.\n\r",
    );
    sslb.write(|w| w.set(SSLB_UNLOCK)); // attempt to remove the protection
    ifer0.write(|w| w.set(0x6666_6666)); // attempt a new value
    reglock_ifer0.write(|w| w.set(0x6666_6666)); // attempt a new value with lock
    if ifer0.read().bits() == 0x5555_5555 {
        // RegisterLockMaintained
        serial.write_bytes(
            b"\n\rSIUL2_IFER0 remains 0x55555555 despite clearing softlock. Register protection hardlock is \
              successful.\n\r",
        );
    }
    serial.write_bytes(b"\n\rEnd of MPC5744P register protection test.\n\r");

    loop {
        i = core::hint::black_box(i).wrapping_add(1);
    }
}
