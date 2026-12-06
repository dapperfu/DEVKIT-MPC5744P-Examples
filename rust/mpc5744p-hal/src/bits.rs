//! Bit-field helpers for the register encoders of the drivers.
//!
//! The drivers write registers with the PAC's typed writers, and keep the
//! value they write in a pure function (`const fn`) of the old register
//! value and the new settings. These helpers do the bit arithmetic of those
//! functions, so the arithmetic is written once and tested on the host.
//!
//! Positions are LSB-0, as in the SVD's `bitOffset`, not the MSB-0 numbering
//! of the reference manual: a field "M0@0+3" of the SVD is `shift 0, width 3`.

/// `word` with the `width`-bit field at `shift` set to `value`, or `None`
/// if `value` does not fit the field.
pub const fn set_field(word: u32, shift: u32, width: u32, value: u32) -> Option<u32> {
    let mask = field_mask(width);
    if value > mask || shift + width > 32 {
        return None;
    }
    Some((word & !(mask << shift)) | (value << shift))
}

/// `word` with the `width`-bit field at `shift` (out-of-range values are
/// masked, as the hardware would take the low bits). Use [`set_field`] where
/// a range error must be reported.
pub const fn set_field_masked(word: u32, shift: u32, width: u32, value: u32) -> u32 {
    let mask = field_mask(width);
    (word & !(mask << shift)) | ((value & mask) << shift)
}

/// The value of the `width`-bit field at `shift` of `word`.
pub const fn get_field(word: u32, shift: u32, width: u32) -> u32 {
    (word >> shift) & field_mask(width)
}

/// `word` with bit `n` set (`on`) or cleared.
pub const fn with_bit(word: u32, n: u32, on: bool) -> u32 {
    if on {
        word | (1 << n)
    } else {
        word & !(1 << n)
    }
}

/// `word` with every bit of `mask` set (`on`) or cleared.
pub const fn with_mask(word: u32, mask: u32, on: bool) -> u32 {
    if on {
        word | mask
    } else {
        word & !mask
    }
}

/// The low `width` bits, all ones (`width` up to 32).
pub const fn field_mask(width: u32) -> u32 {
    if width >= 32 { u32::MAX } else { (1 << width) - 1 }
}

// The SVD's field positions, checked at compile time.
const _: () = assert!(matches!(set_field(0, 12, 3, 2), Some(0x2000)));
const _: () = assert!(matches!(set_field(0, 0, 3, 8), None));
const _: () = assert!(get_field(0x220F, 8, 4) == 2);
const _: () = assert!(with_bit(0, 31, true) == 0x8000_0000);

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn set_field_replaces_only_its_bits() {
        assert_eq!(set_field(0xFFFF_FFFF, 4, 3, 0), Some(0xFFFF_FF8F));
        assert_eq!(set_field(0, 20, 3, 5), Some(0x0050_0000));
        assert_eq!(set_field(0, 0, 3, 8), None, "8 does not fit 3 bits");
        assert_eq!(set_field(0, 30, 2, 3), Some(0xC000_0000));
        assert_eq!(set_field(0, 30, 3, 1), None, "field past bit 31");
    }

    #[test]
    fn masked_set_and_get() {
        assert_eq!(set_field_masked(0, 4, 2, 0b111), 0b0011_0000);
        assert_eq!(get_field(0x0000_3F00, 8, 6), 0x3F);
        assert_eq!(get_field(u32::MAX, 0, 32), u32::MAX);
    }

    #[test]
    fn bits_and_masks() {
        assert_eq!(with_bit(0x80, 7, false), 0);
        assert_eq!(with_bit(0, 0, true), 1);
        assert_eq!(with_mask(0, 0x0F0, true), 0x0F0);
        assert_eq!(with_mask(0xFFFF, 0x0F0, false), 0xFF0F);
        assert_eq!(field_mask(0), 0);
        assert_eq!(field_mask(5), 0x1F);
        assert_eq!(field_mask(32), u32::MAX);
    }
}
