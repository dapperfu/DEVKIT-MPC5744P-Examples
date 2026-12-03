//! Flash: the platform flash controller (PFLASH, MPC5744P RM ch. 31) and the
//! embedded flash memory controller (C55FMC, ch. 32), plus the SRAM
//! controller (PRAMC, ch. 30) setting that goes with them.
//!
//! # Read timing
//!
//! The flash wait states and prefetching (`PFCR1`) must match the system
//! clock. They cannot be changed by code that runs from flash, so
//! [`configure_memory`] does what the C examples' `memory_config_16mhz()`
//! and `memory_config_160mhz()` do: it writes three VLE instructions
//! (`e_stw r3,0(r4); mbar; se_blr`) to the stack and calls them for each
//! register.
//!
//! # Program and erase
//!
//! [`C55fmc`] runs the program/erase sequences of the FLASH_ECC example:
//! select the operation in `MCR`, make the interlock write to the target
//! address, start the high voltage (`MCR[EHV]`) and wait for `MCR[DONE]`.

use crate::pac;

/// `PFCR1` for a 16 MHz system clock (`0x00152117`): prefetch for core
/// instruction masters, pipelined access (APC = 1), 1 wait state
/// (RWSC = 1), instruction prefetch on miss or hit, line buffers on.
pub const PFCR1_16MHZ: u32 = 0x0015_2117;
/// `PFCR1` for a 160 MHz system clock (`0x00152417`): as
/// [`PFCR1_16MHZ`] with 4 wait states (RWSC = 4).
pub const PFCR1_160MHZ: u32 = 0x0015_2417;
/// `PFCR3`: all buffers for every port, fixed priority arbitration, BAF
/// access allowed.
pub const PFCR3_BASIC: u32 = 0x0000_0000;
/// `PFAPR`: read and write access to the flash array for every master.
pub const PFAPR_BASIC: u32 = 0xFFFF_FFFF;

/// Writes `value` to `addr` with a store executed from the stack (the
/// examples' `mem_write_code_vle`), so that flash controller settings can
/// change while the program otherwise runs from flash.
///
/// # Safety
///
/// `addr` must be a register the write is valid for. The stack (local data
/// memory) must be executable and the data cache off, as after
/// `mpc5744p-rt`'s startup.
#[inline(never)]
pub unsafe fn write_from_ram(value: u32, addr: u32) {
    // e_stw r3,0(r4); mbar; se_blr; se_blr
    let mut code = [0u32; 3];
    let p = code.as_mut_ptr();
    unsafe {
        p.write_volatile(0x5464_0000);
        p.add(1).write_volatile(0x7C00_06AC);
        p.add(2).write_volatile(0x0004_0004);
        let f: unsafe extern "C" fn(u32, u32) = core::mem::transmute(p);
        f(value, addr);
    }
    core::hint::black_box(&code);
}

/// Sets the flash read timing and the SRAM controller (the C examples'
/// `memory_config_16mhz()`/`memory_config_160mhz()`): `mbar`, then
/// `PFCR1 = pfcr1`, `PFCR3`, `PFAPR` from RAM, and `PRAMC.PRCR1 = 0`.
pub fn configure_memory(pflash: &pac::Pflash, pramc: &pac::Pramc, pfcr1: u32) {
    e200::asm::mbar();
    // SAFETY: PFCR1, PFCR3 and PFAPR accept these values; the write runs
    // from the stack as the runtime's startup leaves it.
    unsafe {
        write_from_ram(pfcr1, pflash.pfcr1().as_ptr() as u32);
        write_from_ram(PFCR3_BASIC, pflash.pfcr3().as_ptr() as u32);
        write_from_ram(PFAPR_BASIC, pflash.pfapr().as_ptr() as u32);
    }
    // RAM port 0: burst optimised, no wait states.
    pramc.prcr1().write(|w| w.set(0));
}

/// The C55FMC driver.
pub struct C55fmc {
    fmc: pac::C55fmc,
}

impl C55fmc {
    /// Takes C55FMC.
    pub fn new(fmc: pac::C55fmc) -> Self {
        Self { fmc }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::c55fmc::RegisterBlock {
        &self.fmc
    }

    /// Unlocks every block for program and erase (`LOCK0..3 = 0`).
    pub fn unlock_all(&mut self) {
        self.fmc.lock0().write(|w| w.set(0));
        self.fmc.lock1().write(|w| w.set(0));
        self.fmc.lock2().write(|w| w.set(0));
        self.fmc.lock3().write(|w| w.set(0));
    }

    fn run_high_voltage(&mut self) {
        self.fmc.mcr().modify(|_, w| w.ehv().set_bit());
        while !self.fmc.mcr().read().done().bit() {}
        self.fmc.mcr().modify(|_, w| w.ehv().clear_bit());
    }

    /// Erases the large (256 KiB) blocks selected in `sel2` (bit n = block
    /// n), using `interlock` (an address in a selected block) for the
    /// interlock write: `MCR.ERS = 1; SEL2 = sel2; *interlock = 0xFFFFFFFF;
    /// MCR.EHV = 1; wait MCR.DONE; MCR.EHV = 0; MCR.ERS = 0`.
    ///
    /// # Safety
    ///
    /// Erases flash; the program must not run from or rely on the blocks.
    pub unsafe fn erase_large_blocks(&mut self, sel2: u32, interlock: *mut u32) {
        self.fmc.mcr().modify(|_, w| w.ers().set_bit());
        self.fmc.sel2().write(|w| w.set(sel2));
        unsafe { interlock.write_volatile(0xFFFF_FFFF) };
        self.run_high_voltage();
        self.fmc.mcr().modify(|_, w| w.ers().clear_bit());
    }

    /// Programs the doubleword at `addr`: `MCR.PGM = 1`, the two words
    /// (the first is the interlock write), `MCR.EHV = 1`, wait for
    /// `MCR.DONE`, `MCR.EHV = 0`, `MCR.PGM = 0`. Programming over data that
    /// is not erased produces an ECC error, which the FLASH_ECC example
    /// relies on.
    ///
    /// # Safety
    ///
    /// Programs flash at `addr` (8-byte aligned, in an unlocked block).
    pub unsafe fn program_doubleword(&mut self, addr: *mut u32, words: [u32; 2]) {
        self.fmc.mcr().modify(|_, w| w.pgm().set_bit());
        unsafe {
            addr.write_volatile(words[0]);
            addr.add(1).write_volatile(words[1]);
        }
        self.run_high_voltage();
        self.fmc.mcr().modify(|_, w| w.pgm().clear_bit());
    }
}
