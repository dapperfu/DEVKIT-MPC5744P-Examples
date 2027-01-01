//! A small XCP master: reads and writes the variables of an A2L file.

use std::collections::HashMap;
use std::fs;
use std::path::Path;

use regex::Regex;

use crate::Result;

pub const REQUEST_ID: u32 = 0x7E0;
pub const ANSWER_ID: u32 = 0x7E1;

const CONNECT: u8 = 0xFF;
const SET_MTA: u8 = 0xF6;
const UPLOAD: u8 = 0xF5;
const DOWNLOAD: u8 = 0xF0;
const POSITIVE: u8 = 0xFF;
const ERROR: u8 = 0xFE;

#[derive(Debug, Clone, Copy, PartialEq)]
enum Type { U8, I8, U16, I16, U32, I32, U64, I64, F32, F64 }

impl Type {
    fn new(name: &str) -> Result<Self> {
        Ok(match name {
            "UBYTE" => Self::U8,
            "SBYTE" => Self::I8,
            "UWORD" => Self::U16,
            "SWORD" => Self::I16,
            "ULONG" => Self::U32,
            "SLONG" => Self::I32,
            "A_UINT64" => Self::U64,
            "A_INT64" => Self::I64,
            "FLOAT32_IEEE" => Self::F32,
            "FLOAT64_IEEE" => Self::F64,
            _ => return Err(format!("A2L: unknown type {name}").into()),
        })
    }

    fn size(self) -> usize {
        match self {
            Self::U8 | Self::I8 => 1,
            Self::U16 | Self::I16 => 2,
            Self::U32 | Self::I32 | Self::F32 => 4,
            Self::U64 | Self::I64 | Self::F64 => 8,
        }
    }

    /// Big endian, as the e200. `b` has the size of the type.
    fn decode(self, b: &[u8]) -> f64 {
        let raw = b.iter().fold(0u64, |x, byte| x << 8 | u64::from(*byte));
        match self {
            Self::U8 | Self::U16 | Self::U32 | Self::U64 => raw as f64,
            Self::I8 => f64::from(raw as i8),
            Self::I16 => f64::from(raw as i16),
            Self::I32 => f64::from(raw as i32),
            Self::I64 => raw as i64 as f64,
            Self::F32 => f64::from(f32::from_bits(raw as u32)),
            Self::F64 => f64::from_bits(raw),
        }
    }

    fn encode(self, x: f64) -> Vec<u8> {
        let raw = match self {
            Self::U8 | Self::U16 | Self::U32 | Self::U64 => x as u64,
            Self::I8 | Self::I16 | Self::I32 | Self::I64 => x as i64 as u64,
            Self::F32 => u64::from((x as f32).to_bits()),
            Self::F64 => x.to_bits(),
        };
        raw.to_be_bytes()[8 - self.size()..].to_vec()
    }
}

#[derive(Debug, Clone, PartialEq)]
struct Variable {
    address: u32,
    kind: Type,
    count: usize,
    writable: bool,
}

fn read_a2l(text: &str) -> Result<HashMap<String, Variable>> {
    // The regex crate has no back references: each kind has its own search.
    let mut out = HashMap::new();
    let dimension = Regex::new(r"MATRIX_DIM (\d+)")?;
    for (section, writable, pattern) in [
        ("MEASUREMENT", false, r#"^\s*"[^"]*" (?<type>\w+)(?s:.*?)ECU_ADDRESS 0x(?<address>[0-9A-Fa-f]+)"#),
        ("CHARACTERISTIC", true, r#"^\s*"[^"]*" \w+ 0x(?<address>[0-9A-Fa-f]+) RL_(?<type>\w+)"#),
    ] {
        let blocks = Regex::new(&format!(r"(?s)/begin {section} (\w+) (.*?)/end {section}"))?;
        let fields = Regex::new(pattern)?;
        for block in blocks.captures_iter(text) {
            let f = fields.captures(&block[2]).ok_or_else(|| format!("A2L: cannot read {}", &block[1]))?;
            out.insert(block[1].to_string(), Variable {
                address: u32::from_str_radix(&f["address"], 16)?,
                kind: Type::new(&f["type"])?,
                count: dimension.captures(&block[2]).map_or(Ok(1), |d| d[1].parse())?,
                writable,
            });
        }
    }
    Ok(out)
}

/// A CAN bus with the board on it, in the time of the board.
pub trait Bus {
    fn send(&mut self, id: u32, data: &[u8]) -> Result<()>;
    /// The next frame with this identifier. Without one, let the board run on a little.
    fn receive(&mut self, id: u32) -> Result<Option<Vec<u8>>>;
    /// Seconds of the board since its start.
    fn now(&self) -> f64;
}

pub struct Xcp<'a, B: Bus> {
    pub bus: &'a mut B,
    variables: HashMap<String, Variable>,
}

impl<'a, B: Bus> Xcp<'a, B> {
    pub fn new(bus: &'a mut B, a2l: &Path) -> Result<Self> {
        let text = fs::read_to_string(a2l).map_err(|e| format!("{}: {e}", a2l.display()))?;
        Ok(Self { bus, variables: read_a2l(&text)? })
    }

    /// Send a command. None without an answer in `timeout` seconds of the board.
    fn request(&mut self, data: &[u8], timeout: f64) -> Result<Option<Vec<u8>>> {
        self.bus.send(REQUEST_ID, data)?;
        let end = self.bus.now() + timeout;
        while self.bus.now() < end {
            match self.bus.receive(ANSWER_ID)? {
                Some(answer) if answer.first() == Some(&POSITIVE) => return Ok(Some(answer)),
                Some(answer) if answer.first() == Some(&ERROR) => {
                    return Err(format!("XCP: command 0x{:02X}: error 0x{:02X}", data[0], answer.get(1).unwrap_or(&0)).into());
                }
                _ => {}
            }
        }
        Ok(None)
    }

    fn command(&mut self, data: &[u8]) -> Result<Vec<u8>> {
        Ok(self.request(data, 0.2)?.ok_or_else(|| format!("XCP: no answer to 0x{:02X}", data[0]))?)
    }

    /// The board may still be starting.
    pub fn connect(&mut self) -> Result<()> {
        for _ in 0..20 {
            if self.request(&[CONNECT, 0], 0.05)?.is_some() {
                return Ok(());
            }
        }
        Err("XCP: the board does not answer".into())
    }

    fn set_address(&mut self, address: u32) -> Result<()> {
        let a = address.to_be_bytes();
        self.command(&[SET_MTA, 0, 0, 0, a[0], a[1], a[2], a[3]]).map(|_| ())
    }

    fn variable(&self, name: &str) -> Result<Variable> {
        self.variables.get(name).cloned().ok_or_else(|| format!("the A2L file has no {name}").into())
    }

    pub fn read(&mut self, name: &str) -> Result<Vec<f64>> {
        let v = self.variable(name)?;
        let size = v.count * v.kind.size();
        self.set_address(v.address)?;
        let mut data = Vec::with_capacity(size);
        while data.len() < size {
            let n = (size - data.len()).min(7);
            let answer = self.command(&[UPLOAD, n as u8])?;
            data.extend(answer.get(1..=n).ok_or("XCP: short answer to an upload")?);
        }
        Ok(data.chunks(v.kind.size()).map(|b| v.kind.decode(b)).collect())
    }

    /// Write the same value to every element.
    pub fn write(&mut self, name: &str, value: f64) -> Result<()> {
        let v = self.variable(name)?;
        if !v.writable {
            return Err(format!("{name} is a measurement").into());
        }
        self.set_address(v.address)?;
        // Four bytes at a time, which keeps elements whole and aligned.
        for part in v.kind.encode(value).repeat(v.count).chunks(4) {
            self.command(&[&[DOWNLOAD, part.len() as u8], part].concat())?;
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn numbers_survive_the_way_to_the_board() {
        for (kind, x) in [(Type::U8, 200.0), (Type::I8, -5.0), (Type::U16, 65535.0), (Type::I16, -300.0),
            (Type::U32, 4e9), (Type::I32, -7.0), (Type::I64, -1e12), (Type::F32, -0.25), (Type::F64, 0.1)] {
            let bytes = kind.encode(x);
            assert_eq!(bytes.len(), kind.size());
            assert_eq!(kind.decode(&bytes), x);
        }
        assert_eq!(Type::U16.encode(258.0), [1, 2]);
    }

    #[test]
    fn variables_of_an_a2l_file() {
        let text = "/begin MEASUREMENT A \"text\" FLOAT32_IEEE NO 0 0 0 1\n ECU_ADDRESS 0x40000010\n MATRIX_DIM 6\n/end MEASUREMENT\n\
                    /begin CHARACTERISTIC B \"\" VALUE 0x40000020 RL_UWORD 0 NO 0 1\n/end CHARACTERISTIC";
        let v = read_a2l(text).unwrap();
        assert_eq!(v["A"], Variable { address: 0x4000_0010, kind: Type::F32, count: 6, writable: false });
        assert_eq!(v["B"], Variable { address: 0x4000_0020, kind: Type::U16, count: 1, writable: true });
    }
}
