//! What the pads do in a scenario: waveforms like those of the firmware.

use crate::{Result, format_g};

/// Pad, frequency and duty cycle of the specification, section 4.2.
const PWM: [(&str, f64, f64); 6] = [
    ("pd10", 1000.0, 0.15), ("pd11", 1000.0, 0.30), ("pf0", 2000.0, 0.45),
    ("pd14", 2000.0, 0.60), ("pg3", 4000.0, 0.75), ("pg4", 4000.0, 0.90),
];
pub const UART_BAUD: f64 = 115200.0;
const SENT_TICK: f64 = 3e-6;
pub const CAN_BIT: f64 = 2e-6;
/// The first CAN bit starts here.
pub const CAN_START: f64 = 10e-6;
/// Dominant 0. Not a frame: bits to compare, with a run of five of each.
pub const CAN_BITS: &str = "0101100011111000001101011111";

/// A level from a time on.
pub type Step = (f64, f64);

/// The steps as a PWL source, with edges of 5 ns.
pub fn pwl(steps: &[Step]) -> String {
    const EDGE: f64 = 5e-9;
    let mut out = String::from("PWL(");
    let mut last = None;
    for &(t, level) in steps {
        match last {
            Some(last) if t > 0.0 => out += &format!("{t:.9e} {last} {:.9e} {level} ", t + EDGE),
            _ => out += &format!("0 {level} "),
        }
        last = Some(level);
    }
    out.trim_end().to_string() + ")"
}

fn uart(text: &str, start: f64) -> Vec<Step> {
    let mut steps = vec![(0.0, 1.0)];
    let mut t = start;
    for byte in text.bytes() {
        let bits = std::iter::once(false).chain((0..8).map(|n| byte >> n & 1 == 1)).chain([true]);
        for bit in bits {
            steps.push((t, if bit { 1.0 } else { -1.0 }));
            t += 1.0 / UART_BAUD;
        }
    }
    steps
}

/// SENT CRC: polynomial 0x1D, seed 5, with a zero nibble at the end.
pub fn sent_crc(data: &[u8]) -> u8 {
    data.iter().chain([&0]).fold(5u8, |crc, nibble| {
        (0..4).rev().fold(crc, |crc, bit| {
            ((crc << 1 | nibble >> bit & 1) ^ if crc & 8 != 0 { 0x1D } else { 0 }) & 15
        })
    })
}

/// Status, six data nibbles and CRC of output `n`.
pub fn sent_frame(n: u8) -> Vec<u8> {
    let data = [1 + n, 2, 11, 7, 12, 4];
    let mut frame = vec![0];
    frame.extend(data);
    frame.push(sent_crc(&data));
    frame
}

fn sent(nibbles: &[u8], start: f64) -> Vec<Step> {
    let mut steps = vec![(0.0, 1.0)];
    let mut t = start;
    for ticks in std::iter::once(56.0).chain(nibbles.iter().map(|n| 12.0 + f64::from(*n))).chain([12.0]) {
        steps.extend([(t, -1.0), (t + 5.0 * SENT_TICK, 1.0)]);
        t += ticks * SENT_TICK;
    }
    steps
}

fn can(low: f64, high: f64) -> Vec<Step> {
    let bits = CAN_BITS.chars().enumerate();
    std::iter::once((0.0, high))
        .chain(bits.map(|(n, b)| (CAN_START + n as f64 * CAN_BIT, if b == '1' { high } else { low })))
        .collect()
}

/// The voltage sources of a named stimulus, and their values.
pub fn sources(name: &str) -> Result<Vec<(String, String)>> {
    let on_pad = |pad: &str, steps: &[Step]| (format!("vg_{pad}"), pwl(steps));
    Ok(match name {
        "pwm" => PWM.iter().map(|(pad, f, duty)| {
            (format!("vg_{pad}"), format!("PULSE(-1 1 20u 5n 5n {:.9e} {:.9e})", duty / f - 5e-9, 1.0 / f))
        }).collect(),
        // A walking one
        "gpio" => ["pa5", "pa6", "pa7"].iter().enumerate().map(|(n, pad)| {
            let t = (20.0 + 20.0 * n as f64) * 1e-6;
            on_pad(pad, &[(0.0, -1.0), (t, 1.0), (t + 20e-6, -1.0)])
        }).collect(),
        "uart" => {
            let host: Vec<Step> = uart("PC>", 50e-6).iter().map(|&(t, v)| (t, if v > 0.0 { 3.3 } else { 0.0 })).collect();
            vec![on_pad("pf14", &uart("HIL!", 50e-6)), on_pad("pb2", &uart("SDA", 50e-6)), ("vhost_txd".into(), pwl(&host))]
        }
        "sent" => (0..3).map(|n| on_pad(&format!("pf{}", 4 + n), &sent(&sent_frame(n), 30e-6))).collect(),
        "can_mcu" => ["pb0", "pa14"].iter().map(|pad| on_pad(pad, &can(-1.0, 1.0))).collect(),
        "can_host" => {
            let bits = pwl(&can(0.0, 3.3));
            vec![("vhost_can0".into(), bits.clone()), ("vhost_can1".into(), bits),
                ("vg_pb0".into(), "1".into()), ("vg_pa14".into(), "1".into())]
        }
        "pwm_faults" => [("pf7", 20.0), ("pf11", 30.0), ("pf10", 40.0)].iter().map(|(pad, t)| {
            on_pad(pad, &[(0.0, -1.0), (t * 1e-6, 1.0), ((t + 30.0) * 1e-6, -1.0)])
        }).collect(),
        // PA8 and its pull-up
        "hil_enable" => vec![("vp_pa8".into(), format_g(1.0))],
        _ => return Err(format!("unknown stimulus {name}").into()),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn crc_follows_the_polynomial() {
        // Independent: bitwise long division of seed, data and zero nibble.
        let data = [1u8, 2, 11, 7, 12, 4];
        let mut bits: Vec<u8> = vec![0, 1, 0, 1];
        for n in data.iter().chain([&0]) {
            bits.extend((0..4).rev().map(|b| n >> b & 1));
        }
        for i in 0..bits.len() - 4 {
            if bits[i] == 1 {
                for (k, p) in [1, 1, 1, 0, 1].iter().enumerate() {
                    bits[i + k] ^= p;
                }
            }
        }
        let rest = bits[bits.len() - 4..].iter().fold(0, |x, b| x << 1 | b);
        assert_eq!(sent_crc(&data), rest);
    }
}
