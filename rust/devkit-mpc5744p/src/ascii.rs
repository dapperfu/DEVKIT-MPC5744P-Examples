//! Number to ASCII conversions of the C examples.
//!
//! The examples print over the UART without `printf`, using these helpers
//! from their `main.c` files. They are reproduced with their exact results,
//! including their quirks: [`itoa`] writes no terminating NUL, and the two
//! `ftoa` variants differ only in whether a negative number gets a `-`.

/// `HexToASCII_Word()`: the 8 upper case hex digits of `input`, most
/// significant first, into `buffer` (no NUL).
pub fn hex_word(input: u32, buffer: &mut [u8; 8]) {
    let mut number = input;
    for i in 0..8 {
        let temp = number & 0xF;
        // 'A' does not follow '9' in ASCII, hence the extra 7.
        buffer[8 - (i + 1)] = if temp > 9 { temp as u8 + b'0' + 7 } else { temp as u8 + b'0' };
        number >>= 4;
    }
}

/// `ftoa()` of the TSENS example: `number` with `precision` decimals and a
/// leading `-` if negative, NUL-terminated, into `buf`.
///
/// The arithmetic is the C function's, in `f32`: the integer part is
/// `number as u32` (0 for a negative number, as the e200's `efsctuiz`), the
/// decimals are `(number - integer) * 10^precision` truncated.
pub fn ftoa(number: f32, buf: &mut [u8], precision: u8) {
    ftoa_impl(number, buf, precision, true);
}

/// `ftoa()` of the eTimer frequency measurement example, which has no sign
/// handling; otherwise as [`ftoa`].
pub fn ftoa_unsigned(number: f32, buf: &mut [u8], precision: u8) {
    ftoa_impl(number, buf, precision, false);
}

fn ftoa_impl(number: f32, buf: &mut [u8], precision: u8, signed: bool) {
    let mut temp = [0u8; 100];
    let mut integer = number as u32;
    let mut decimal_part = number - integer as f32;
    let mut index: i32 = 0;
    let mut i = 0usize;
    if signed && number < 0.0 {
        buf[i] = b'-';
        i += 1;
    }
    // Integer part, ones first, at least one digit.
    loop {
        temp[index as usize] = (integer % 10) as u8 + b'0';
        integer /= 10;
        index += 1;
        if integer == 0 {
            break;
        }
    }
    index -= 1;
    while index >= 0 {
        buf[i] = temp[index as usize];
        i += 1;
        index -= 1;
    }
    buf[i] = b'.';
    i += 1;
    for _ in 0..precision {
        decimal_part *= 10.0;
    }
    let mut decimal = decimal_part as u32;
    index = 0;
    while index < precision as i32 {
        temp[index as usize] = (decimal % 10) as u8 + b'0';
        decimal /= 10;
        index += 1;
    }
    index -= 1;
    while index >= 0 {
        buf[i] = temp[index as usize];
        i += 1;
        index -= 1;
    }
    buf[i] = 0;
}

/// `itoa()` of the TSENS example: the decimal digits of `number` into
/// `buffer`, with a leading `-` if `signed` and bit 31 is set (the number is
/// then negated as a `u32`). Like the C function it writes no terminating
/// NUL, so a shorter number leaves the end of a longer one in place.
pub fn itoa(number: u32, buffer: &mut [u8], signed: bool) {
    let mut number = number;
    let mut temp = [0u8; 100];
    let mut i = 0usize;
    let mut j: i32 = 0;
    if number == 0 {
        buffer[0] = b'0';
        return;
    }
    if signed && number & 1 << 31 != 0 {
        buffer[i] = b'-';
        i += 1;
        number = number.wrapping_neg();
    }
    while number != 0 {
        temp[j as usize] = (number % 10) as u8 + b'0';
        j += 1;
        number /= 10;
    }
    j -= 1;
    while j >= 0 {
        buffer[i] = temp[j as usize];
        i += 1;
        j -= 1;
    }
}
