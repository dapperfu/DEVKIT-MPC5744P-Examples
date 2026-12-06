//! Register protection of the SIUL2 (SVD blocks `SIUL2_REGLOCK`,
//! `SIUL2_LOCKBITS` and `SIUL2_GLOBALLOCK`), as the C example
//! `SIUL_RegisterProtection_MPC5744P` shows it.
//!
//! Three levels protect the SIUL2 registers:
//!
//! - A **soft lock** of one register. A write through the mirror in
//!   `SIUL2_REGLOCK` writes the value *and* sets the register's soft lock,
//!   and then writes to the register itself are ignored. The soft lock is
//!   cleared through `SIUL2_LOCKBITS.SSLB[n]`, which has write-enable bits
//!   (`WE0`..`WE3`, bits 7:4) and lock bits (`SLB0`..`SLB3`, bits 3:0): a
//!   write with the enables set copies the lock bits.
//! - A **hard lock** of all protectable lock bits, `SIUL2_GLOBALLOCK.GCR[HLB]`.
//!   Once set, the soft locks cannot be cleared again until reset.
//!
//! The C example's sequence is: `SIUL2_REGLOCK.IFER0 = v` (write and soft
//! lock), a write that the lock ignores, `SSLB[14] = 0xF0` (clear the soft
//! lock of IFER0, which is at SIUL2 offset 0x38), and finally `GCR[HLB] = 1`.
//!
//! # Safety assumptions
//!
//! - The soft lock of a register is cleared only through `SSLB`, and the
//!   hard lock is never cleared by this driver. [`RegisterProtection::hard_lock`]
//!   is irreversible until reset: call it only when the application will not
//!   need to change a locked register again.
//! - The raw mirror write [`RegisterProtection::write_mirror`] is bounded to
//!   the SIUL2 register block, so it cannot write outside the SIUL2.
//!
//! # Verification status
//!
//! The index and bit values are those of the C example, checked at compile
//! time and by host unit tests. The lock behaviour on a board is not
//! verified by this crate (the C example demonstrates it on the board).

use crate::pac;

/// The number of `SSLB` registers (the SVD's dimension of
/// `SIUL2_LOCKBITS.SSLB`, one byte each).
pub const SSLB_COUNT: usize = 1535;

/// Write enables of all four lock bits of an `SSLB` register (`WE0`..`WE3`,
/// bits 7:4) with the lock bits clear (`SLB0`..`SLB3`, bits 3:0): clears the
/// soft locks of the register group.
pub const SSLB_CLEAR_ALL: u8 = 0xF0;

/// The `SSLB` index of the SIUL2 register at byte `offset` (the C example:
/// IFER0 at offset 0x38 is `SSLB[14]`).
pub const fn sslb_index(offset: u32) -> usize {
    (offset / 4) as usize
}

// The C example's values, checked at compile time.
const _: () = assert!(sslb_index(0x38) == 14);
const _: () = assert!(SSLB_CLEAR_ALL == 0xF0);

/// Errors of the register protection.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The offset is not a 32-bit register inside the SIUL2 block.
    OutOfBlock,
}

/// The SIUL2 register protection: the mirror, the lock bits and the global
/// lock.
pub struct RegisterProtection {
    reglock: pac::Siul2Reglock,
    lockbits: pac::Siul2Lockbits,
    globallock: pac::Siul2Globallock,
}

impl RegisterProtection {
    /// Takes the three blocks.
    pub fn new(
        reglock: pac::Siul2Reglock,
        lockbits: pac::Siul2Lockbits,
        globallock: pac::Siul2Globallock,
    ) -> Self {
        Self {
            reglock,
            lockbits,
            globallock,
        }
    }

    /// The mirror register block (`SIUL2_REGLOCK`).
    pub fn reglock(&self) -> &pac::siul2::RegisterBlock {
        &self.reglock
    }

    /// The lock bits (`SIUL2_LOCKBITS`).
    pub fn lockbits(&self) -> &pac::siul2_lockbits::RegisterBlock {
        &self.lockbits
    }

    /// The global lock (`SIUL2_GLOBALLOCK`).
    pub fn globallock(&self) -> &pac::siul2_globallock::RegisterBlock {
        &self.globallock
    }

    /// Releases the three blocks.
    pub fn free(self) -> (pac::Siul2Reglock, pac::Siul2Lockbits, pac::Siul2Globallock) {
        (self.reglock, self.lockbits, self.globallock)
    }

    /// Writes `value` to the SIUL2 register at byte `offset` through the
    /// mirror, which sets the register's soft lock (`SIUL2_REGLOCK.x.R =
    /// value`).
    ///
    /// The offset must be a 32-bit register inside the SIUL2 block.
    pub fn write_mirror(&mut self, offset: u32, value: u32) -> Result<(), Error> {
        let size = core::mem::size_of::<pac::siul2::RegisterBlock>();
        if offset % 4 != 0 || offset as usize + 4 > size {
            return Err(Error::OutOfBlock);
        }
        let base = pac::Siul2Reglock::ptr() as *mut u8;
        // SAFETY: the offset is a 4-byte aligned address inside the SIUL2
        // register block (checked above), and the mirror is a volatile
        // 32-bit register at that offset.
        unsafe { core::ptr::write_volatile(base.add(offset as usize).cast::<u32>(), value) };
        Ok(())
    }

    /// Writes the IFER0 mirror, which sets its soft lock (the C example's
    /// `SIUL2_REGLOCK.IFER0.R = value`).
    pub fn write_mirror_ifer0(&mut self, value: u32) {
        self.reglock.ifer0().write(|w| w.set(value));
    }

    /// Sets the write-enable and lock bits of `SSLB[index]` (`SSLB.R = bits`).
    /// Use [`SSLB_CLEAR_ALL`] to clear the soft locks of a group, as the C
    /// example does before it writes a locked register.
    pub fn write_sslb(&mut self, index: usize, bits: u8) -> Result<(), Error> {
        if index >= SSLB_COUNT {
            return Err(Error::OutOfBlock);
        }
        self.lockbits.sslb(index).write(|w| w.set(bits));
        Ok(())
    }

    /// Hard-locks all protectable lock bits (`SIUL2_GLOBALLOCK.GCR[HLB] = 1`).
    /// It stays set until reset.
    pub fn hard_lock(&mut self) {
        self.globallock.gcr().modify(|r, w| w.set(r.bits() | 1 << 31));
    }

    /// Whether the hard lock is set (`GCR[HLB]`).
    pub fn is_hard_locked(&self) -> bool {
        self.globallock.gcr().read().hlb().bit()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sslb_indices_follow_the_offsets() {
        assert_eq!(sslb_index(0), 0);
        assert_eq!(sslb_index(0x38), 14);
        assert_eq!(sslb_index(0x3C), 15);
    }

    #[test]
    fn sslb_index_is_in_the_block() {
        assert!(sslb_index(0x38) < SSLB_COUNT);
    }

    #[test]
    fn clear_all_enables_every_write_enable() {
        // WE0..WE3 are bits 7:4 and the lock bits 3:0 are clear.
        assert_eq!(SSLB_CLEAR_ALL & 0x0F, 0);
        assert_eq!(SSLB_CLEAR_ALL >> 4, 0xF);
    }
}
