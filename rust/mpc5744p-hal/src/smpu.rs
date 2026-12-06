//! System memory protection unit (SMPU_0, MPC5744P RM ch. 20).
//!
//! Region descriptors give bus masters access rights to address ranges and
//! can make a range cache inhibited. Once the SMPU is enabled (`CESR0[GVLD]`)
//! every access outside the valid regions faults, so the C examples'
//! `smpu_config()` describes the SRAM, the flash and the peripheral space
//! before enabling it.

use crate::pac;

/// One region descriptor.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Region {
    /// First address.
    pub start: u32,
    /// Last address (inclusive).
    pub end: u32,
    /// Access rights of bus masters 0..15, 2 bits each (`WORD2`;
    /// `0xFFFF_FFFF` gives every master read and write access).
    pub permissions: u32,
    /// Cache inhibit (`WORD3[CI]`).
    pub cache_inhibit: bool,
}

/// The SMPU driver.
pub struct Smpu {
    smpu: pac::Smpu0,
}

impl Smpu {
    /// Takes SMPU_0.
    pub fn new(smpu: pac::Smpu0) -> Self {
        Self { smpu }
    }

    /// The registers.
    pub fn regs(&self) -> &pac::smpu_0::RegisterBlock {
        &self.smpu
    }

    /// Disables the SMPU (`CESR0.B.GVLD = 0`).
    pub fn disable(&mut self) {
        self.smpu.cesr0().modify(|_, w| w.gvld().clear_bit());
    }

    /// Enables the SMPU (`CESR0.B.GVLD = 1`).
    pub fn enable(&mut self) {
        self.smpu.cesr0().modify(|_, w| w.gvld().set_bit());
    }

    /// Writes region descriptor `n` and marks it valid, as `smpu_config()`
    /// does: `WORD0`, `WORD1`, `WORD2`, then `WORD3.B.CI = 1` if cache
    /// inhibited, then `WORD3.B.VLD = 1`.
    pub fn set_region(&mut self, n: usize, region: &Region) {
        let rgd = self.smpu.rgd(n);
        rgd.word0().write(|w| w.set(region.start));
        rgd.word1().write(|w| w.set(region.end));
        rgd.word2().write(|w| w.set(region.permissions));
        if region.cache_inhibit {
            rgd.word3().modify(|_, w| w.ci().set_bit());
        }
        rgd.word3().modify(|_, w| w.vld().set_bit());
    }
}
