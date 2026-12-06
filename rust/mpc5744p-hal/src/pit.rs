//! Periodic interrupt timer (PIT_0, MPC5744P RM ch. 44).
//!
//! Four 32-bit down counters clocked by the peripheral bridge clock
//! (PBRIDGEx_CLK). A channel counts from `LDVAL` down to 0, sets its flag
//! `TIF` (and requests interrupt `PIT_0_CHn` if `TIE` is set), and reloads.
//! The module must be enabled (`MCR.MDIS = 0`) before its other registers are
//! written.

use crate::pac;

/// The PIT driver.
pub struct Pit {
    pit: pac::Pit0,
}

impl Pit {
    /// Takes PIT_0. The module is left as it is (disabled after reset).
    pub fn new(pit: pac::Pit0) -> Self {
        Self { pit }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::pit_0::RegisterBlock {
        &self.pit
    }

    /// Releases PIT_0.
    pub fn free(self) -> pac::Pit0 {
        self.pit
    }

    /// Enables the module clock (`MCR.B.MDIS = 0`).
    pub fn enable(&mut self) {
        self.pit.mcr().modify(|_, w| w.mdis().clear_bit());
    }

    /// Disables the module clock (`MCR.B.MDIS = 1`).
    pub fn disable(&mut self) {
        self.pit.mcr().modify(|_, w| w.mdis().set_bit());
    }

    /// Stops the timers while the core is halted by a debugger
    /// (`MCR.B.FRZ`).
    pub fn freeze_in_debug(&mut self, freeze: bool) {
        self.pit.mcr().modify(|_, w| w.frz().bit(freeze));
    }

    /// Sets the reload value of channel `ch` (`TIMER[ch].LDVAL.R`): the
    /// channel expires every `ldval + 1` clocks.
    pub fn set_load(&mut self, ch: usize, ldval: u32) {
        self.pit.timer(ch).ldval().write(|w| w.set(ldval));
    }

    /// Enables the interrupt of channel `ch` (`TCTRL.B.TIE = 1`).
    pub fn listen(&mut self, ch: usize) {
        self.pit.timer(ch).tctrl().modify(|_, w| w.tie().set_bit());
    }

    /// Starts channel `ch` (`TCTRL.B.TEN = 1`).
    pub fn start(&mut self, ch: usize) {
        self.pit.timer(ch).tctrl().modify(|_, w| w.ten().set_bit());
    }

    /// Stops channel `ch` (`TCTRL.B.TEN = 0`).
    pub fn stop(&mut self, ch: usize) {
        self.pit.timer(ch).tctrl().modify(|_, w| w.ten().clear_bit());
    }

    /// Writes the whole control register of channel `ch` (`TCTRL.R`: TEN 0,
    /// TIE 1, CHN 2).
    pub fn set_control(&mut self, ch: usize, tctrl: u32) {
        self.pit.timer(ch).tctrl().write(|w| w.set(tctrl));
    }

    /// Whether channel `ch` has expired since its flag was cleared
    /// (`TFLG.B.TIF`).
    pub fn has_expired(&self, ch: usize) -> bool {
        self.pit.timer(ch).tflg().read().tif().bit()
    }

    /// Clears the flag of channel `ch` (`TFLG.R = 1`; write 1 to clear).
    pub fn clear_flag(&mut self, ch: usize) {
        self.pit.timer(ch).tflg().write(|w| w.tif().set_bit());
    }

    /// Clears the flag of channel `ch` with a read-modify-write
    /// (`TFLG.R |= 1` or `TFLG.B.TIF = 1` in the C examples).
    pub fn clear_flag_rmw(&mut self, ch: usize) {
        self.pit.timer(ch).tflg().modify(|_, w| w.tif().set_bit());
    }
}
