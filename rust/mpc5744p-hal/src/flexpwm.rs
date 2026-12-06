//! Pulse width modulation (FlexPWM_0 and FlexPWM_1, SVD blocks `FlexPWM_0`
//! and `FlexPWM_1`).
//!
//! A FlexPWM has four submodules (`SUB[0]` to `SUB[3]`). Each has its own
//! counter, which counts from `INIT` to the modulo in `VAL1` and wraps, and
//! six compare values `VAL0` to `VAL5` that set the edges of the outputs
//! A, B and X. The module-level registers (`OUTEN`, `MCTRL`, ...) enable the
//! outputs and run and load the submodules. The C example `SGEN_FlexPWM_MPC5744P`
//! sets up submodule 0 with the sequence of [`FlexPwm::configure_submodule`],
//! [`FlexPwm::enable_outputs`], [`FlexPwm::set_val`] and [`FlexPwm::load`],
//! and starts it with [`FlexPwm::run`].
//!
//! The new values of `CTRL1` (prescaler, full cycle reload), `INIT` and the
//! `VALx` registers take effect when the submodule is loaded (`MCTRL.LDOK`),
//! so every change is followed by [`FlexPwm::load`], as the C example does.
//!
//! # Safety assumptions
//!
//! - The outputs drive pins. Enable them ([`FlexPwm::enable_outputs`]) only
//!   after the pins are configured for the FlexPWM (`SIUL2.MSCR`), and only
//!   when the load on the outputs is safe.
//! - Compare values outside the modulo produce no edge in the period; the
//!   driver does not check them against the modulo, because the C example
//!   writes them that way on purpose (`VAL3 = modulo - i`).
//! - Changes take effect at the next load. Between two changes the
//!   application must not depend on the old values.
//!
//! # Verification status
//!
//! The register encodings are checked at compile time against the C
//! example's values and by host unit tests. The waveform is not verified on
//! a board from this crate.

use crate::bits::{set_field, with_bit};
use crate::pac;
use core::ops::Deref;

/// The number of submodules per FlexPWM.
pub const SUBMODULES: u8 = 4;

/// A FlexPWM instance (FlexPWM_0 or FlexPWM_1).
pub trait Instance: Deref<Target = pac::flex_pwm_0::RegisterBlock> {}
impl Instance for pac::FlexPwm0 {}
impl Instance for pac::FlexPwm1 {}

/// The settings of a submodule that [`FlexPwm::configure_submodule`] writes.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SubmoduleConfig {
    /// Prescaler of the counter clock (`CTRL1.PRSC`, 0 to 7: the clock is
    /// divided by 2^PRSC).
    pub prescaler: u8,
    /// Reload at every full cycle (`CTRL1.FULL`).
    pub full_cycle_reload: bool,
    /// The A and B outputs are independent (`CTRL2.INDEP`).
    pub independent_outputs: bool,
    /// The counter's start value (`INIT`).
    pub init: u16,
    /// The period (`VAL1`, the modulo).
    pub modulo: u16,
    /// Dead time of the A/B pair (`DTCNT0`, 11 bits).
    pub dead_time_0: u16,
    /// Dead time of the X pair (`DTCNT1`, 11 bits).
    pub dead_time_1: u16,
}

/// Errors of the FlexPWM driver.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The submodule number is not below 4.
    SubmoduleOutOfRange,
    /// The prescaler does not fit its 3 bits.
    PrescalerOutOfRange,
    /// A value register number is not 0 to 5.
    ValueOutOfRange,
    /// A dead time does not fit its 11 bits.
    DeadTimeOutOfRange,
}

/// `CTRL1` with `PRSC` (bits 6:4) and `FULL` (bit 10) set, the other bits of
/// `ctrl1` kept. The C example writes `0x0400 | (prsc << 4)`.
pub const fn ctrl1_value(ctrl1: u16, prsc: u8, full: bool) -> Option<u16> {
    match set_field(ctrl1 as u32, 4, 3, prsc as u32) {
        Some(w) => Some(with_bit(w, 10, full) as u16),
        None => None,
    }
}

/// `CTRL2` with `INDEP` (bit 13) set to `indep`, the other bits kept.
pub const fn ctrl2_value(ctrl2: u16, indep: bool) -> u16 {
    with_bit(ctrl2 as u32, 13, indep) as u16
}

/// `OUTEN` with the outputs of submodule `sm` set: X (bit `sm`), B (bit
/// `4 + sm`) and A (bit `8 + sm`). The other bits are kept.
pub const fn outen_value(outen: u16, sm: u8, a: bool, b: bool, x: bool) -> Option<u16> {
    if sm >= SUBMODULES {
        return None;
    }
    let sm = sm as u32;
    let w = with_bit(outen as u32, sm, x);
    let w = with_bit(w, 4 + sm, b);
    let w = with_bit(w, 8 + sm, a);
    Some(w as u16)
}

/// The `MCTRL.LDOK` bit of submodule `sm` (bits 3:0).
pub const fn ldok_bit(sm: u8) -> Option<u16> {
    if sm >= SUBMODULES { None } else { Some(1 << sm) }
}

/// The `MCTRL.RUN` bit of submodule `sm` (bits 11:8).
pub const fn run_bit(sm: u8) -> Option<u16> {
    if sm >= SUBMODULES { None } else { Some(1 << (8 + sm)) }
}

// The C example's values, checked at compile time: CTRL1 0x0400 | 4 << 4,
// CTRL2 0x2000 (independent outputs), OUTEN 0x110 (A and B of submodule 0).
const _: () = assert!(matches!(ctrl1_value(0, 4, true), Some(0x0440)));
const _: () = assert!(ctrl2_value(0, true) == 0x2000);
const _: () = assert!(matches!(outen_value(0, 0, true, true, false), Some(0x0110)));
const _: () = assert!(matches!(run_bit(0), Some(0x0100)));

/// The FlexPWM driver.
pub struct FlexPwm<P> {
    pwm: P,
}

impl<P: Instance> FlexPwm<P> {
    /// Takes a FlexPWM. Its registers are left as they are.
    pub fn new(pwm: P) -> Self {
        Self { pwm }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::flex_pwm_0::RegisterBlock {
        &self.pwm
    }

    /// Releases the FlexPWM.
    pub fn free(self) -> P {
        self.pwm
    }

    fn check_sm(sm: u8) -> Result<(), Error> {
        if sm < SUBMODULES { Ok(()) } else { Err(Error::SubmoduleOutOfRange) }
    }

    /// Writes the settings of submodule `sm` (`CTRL1`, `CTRL2`, `DTCNT0`,
    /// `DTCNT1`, `INIT` and `VAL1`). Call [`FlexPwm::load`] to make them take
    /// effect.
    pub fn configure_submodule(&mut self, sm: u8, cfg: &SubmoduleConfig) -> Result<(), Error> {
        Self::check_sm(sm)?;
        if cfg.dead_time_0 > 0x7FF || cfg.dead_time_1 > 0x7FF {
            return Err(Error::DeadTimeOutOfRange);
        }
        let ctrl1 = ctrl1_value(0, cfg.prescaler, cfg.full_cycle_reload).ok_or(Error::PrescalerOutOfRange)?;
        let sub = self.pwm.sub(sm as usize);
        sub.ctrl1().write(|w| w.set(ctrl1));
        sub.ctrl2().write(|w| w.set(ctrl2_value(0, cfg.independent_outputs)));
        sub.dtcnt0().write(|w| w.set(cfg.dead_time_0));
        sub.dtcnt1().write(|w| w.set(cfg.dead_time_1));
        sub.init().write(|w| w.set(cfg.init));
        sub.val1().write(|w| w.set(cfg.modulo));
        Ok(())
    }

    /// Writes compare value `VAL<n>` (n = 0 to 5) of submodule `sm`.
    pub fn set_val(&mut self, sm: u8, n: u8, value: u16) -> Result<(), Error> {
        Self::check_sm(sm)?;
        let sub = self.pwm.sub(sm as usize);
        match n {
            0 => sub.val0().write(|w| w.set(value)),
            1 => sub.val1().write(|w| w.set(value)),
            2 => sub.val2().write(|w| w.set(value)),
            3 => sub.val3().write(|w| w.set(value)),
            4 => sub.val4().write(|w| w.set(value)),
            5 => sub.val5().write(|w| w.set(value)),
            _ => return Err(Error::ValueOutOfRange),
        };
        Ok(())
    }

    /// Enables the X, B and A outputs of submodule `sm` (`OUTEN`).
    pub fn enable_outputs(&mut self, sm: u8, a: bool, b: bool, x: bool) -> Result<(), Error> {
        Self::check_sm(sm)?;
        let outen = self.pwm.outen().read().bits();
        let v = outen_value(outen, sm, a, b, x).ok_or(Error::SubmoduleOutOfRange)?;
        self.pwm.outen().write(|w| w.set(v));
        Ok(())
    }

    /// Loads the new settings of submodule `sm` (`MCTRL.LDOK`), as the C
    /// example does after each change.
    pub fn load(&mut self, sm: u8) -> Result<(), Error> {
        let bit = ldok_bit(sm).ok_or(Error::SubmoduleOutOfRange)?;
        self.pwm.mctrl().modify(|r, w| w.set(r.bits() | bit));
        Ok(())
    }

    /// Runs (`on`) or stops submodule `sm` (`MCTRL.RUN`).
    pub fn run(&mut self, sm: u8, on: bool) -> Result<(), Error> {
        let bit = run_bit(sm).ok_or(Error::SubmoduleOutOfRange)?;
        self.pwm.mctrl().modify(|r, w| {
            let old = r.bits();
            w.set(if on { old | bit } else { old & !bit })
        });
        Ok(())
    }

    /// The counter value of submodule `sm` (`CNT`).
    pub fn counter(&self, sm: u8) -> Result<u16, Error> {
        Self::check_sm(sm)?;
        Ok(self.pwm.sub(sm as usize).cnt().read().bits() as u16)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ctrl1_and_ctrl2() {
        assert_eq!(ctrl1_value(0, 0, false), Some(0));
        assert_eq!(ctrl1_value(0, 7, true), Some(0x0470));
        assert_eq!(ctrl1_value(0, 8, false), None, "PRSC is 3 bits");
        assert_eq!(ctrl2_value(0x2000, false), 0);
        assert_eq!(ctrl2_value(0, true), 0x2000);
    }

    #[test]
    fn outputs_of_each_submodule() {
        assert_eq!(outen_value(0, 1, true, false, false), Some(0x200));
        assert_eq!(outen_value(0, 3, false, true, true), Some(0x0088));
        assert_eq!(outen_value(0, 4, true, true, true), None);
        assert_eq!(outen_value(0x0F00, 0, false, false, false), Some(0x0E00), "other bits are kept");
    }

    #[test]
    fn load_and_run_bits() {
        assert_eq!(ldok_bit(2), Some(0x4));
        assert_eq!(run_bit(3), Some(0x0800));
        assert_eq!(run_bit(4), None);
    }
}
