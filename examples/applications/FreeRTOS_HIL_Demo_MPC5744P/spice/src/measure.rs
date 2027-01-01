//! What a scenario measures on the recorded waveforms.

use std::collections::HashMap;
use std::fmt;

use crate::Result;
use crate::stimulus::{CAN_BIT, CAN_BITS, CAN_START, UART_BAUD, sent_crc};

const SUPPLY_MIDDLE: f64 = 1.65;
const LOGIC_MIDDLE: f64 = 0.5;

#[derive(Debug, Clone, PartialEq)]
pub enum Value {
    Number(f64),
    Text(String),
}

impl fmt::Display for Value {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        match self {
            Self::Number(x) => write!(f, "{x:.6}"),
            Self::Text(t) => write!(f, "'{t}'"),
        }
    }
}

#[derive(Debug, Default)]
pub struct Recording {
    pub time: Vec<f64>,
    pub signals: HashMap<String, Vec<f64>>,
}

/// The nodes that a measure such as `delay:g_pd10>q_pa0` reads.
pub fn nodes(measure: &str) -> Vec<&str> {
    measure.split_once(':').map_or(vec![], |(_, nodes)| nodes.split(['>', '-']).collect())
}

/// Logic nodes are 0 or 1 V, or -1 to 1 V, and the others follow the supply.
fn middle(name: &str) -> f64 {
    if ["q_", "g_", "inrst"].iter().any(|p| name.starts_with(p)) { LOGIC_MIDDLE } else { SUPPLY_MIDDLE }
}

impl Recording {
    fn wave(&self, name: &str) -> Result<&[f64]> {
        Ok(self.signals.get(name).ok_or_else(|| format!("{name} was not recorded"))?)
    }

    fn at(&self, name: &str, t: f64) -> Result<f64> {
        let w = self.wave(name)?;
        let i = self.time.partition_point(|&x| x < t).clamp(1, self.time.len() - 1);
        let (t0, t1) = (self.time[i - 1], self.time[i]);
        Ok(if t1 > t0 { w[i - 1] + (w[i] - w[i - 1]) * (t - t0) / (t1 - t0) } else { w[i] })
    }

    /// Time and direction (true: rising) of every edge from `a` to `b`.
    fn edges(&self, name: &str, a: f64, b: f64) -> Result<Vec<(f64, bool)>> {
        let (w, level) = (self.wave(name)?, middle(name));
        Ok((1..w.len()).filter(|&i| (w[i - 1] < level) != (w[i] < level)).map(|i| {
            let (t0, t1) = (self.time[i - 1], self.time[i]);
            (t0 + (level - w[i - 1]) / (w[i] - w[i - 1]) * (t1 - t0), w[i] > w[i - 1])
        }).filter(|(t, _)| (a..=b).contains(t)).collect())
    }

    fn falls(&self, name: &str, a: f64, b: f64) -> Result<Vec<f64>> {
        Ok(self.edges(name, a, b)?.iter().filter(|(_, up)| !up).map(|(t, _)| *t).collect())
    }

    fn mean(&self, name: &str, a: f64, b: f64) -> Result<f64> {
        let w = self.wave(name)?;
        let area: f64 = (1..w.len()).map(|i| {
            let overlap = self.time[i].min(b) - self.time[i - 1].max(a);
            (w[i - 1] + w[i]) / 2.0 * overlap.max(0.0)
        }).sum();
        Ok(area / (b - a))
    }

    /// Evaluate `kind:node` from time `a` to `b`.
    pub fn measure(&self, what: &str, a: f64, b: f64) -> Result<Value> {
        let (kind, n) = what.split_once(':').ok_or_else(|| format!("invalid measure {what}"))?;
        Ok(match kind {
            "freq" | "duty" => {
                let edges = self.edges(n, a, b)?;
                let rises: Vec<f64> = edges.iter().filter(|(_, up)| *up).map(|(t, _)| *t).collect();
                let &[first, .., last] = rises.as_slice() else { return Ok(Value::Number(0.0)) };
                if kind == "freq" {
                    Value::Number((rises.len() - 1) as f64 / (last - first))
                } else {
                    let falls = edges.iter().filter(|(t, up)| !up && *t > first && *t < last).map(|(t, _)| t);
                    Value::Number(rises.iter().zip(falls).map(|(r, f)| f - r).sum::<f64>() / (last - first))
                }
            }
            "edges" => Value::Number(self.edges(n, a, b)?.len() as f64),
            "mean" => Value::Number(self.mean(n, a, b)?),
            "pp" => {
                let inside = self.time.iter().zip(self.wave(n)?).filter(|(t, _)| (a..=b).contains(*t)).map(|(_, v)| *v);
                let (low, high) = inside.fold((f64::INFINITY, f64::NEG_INFINITY), |(l, h), v| (l.min(v), h.max(v)));
                Value::Number(high - low)
            }
            // At the end of the window. a-b is a difference.
            "level" => {
                let (x, y) = n.split_once('-').map_or((n, None), |(x, y)| (x, Some(y)));
                Value::Number(self.at(x, b)? - y.map_or(Ok(0.0), |y| self.at(y, b))?)
            }
            // An ideal 12-bit converter on the voltage of the sampling capacitor
            "adc" => {
                let ratio = self.mean(n, a, b)? / self.mean("vdd_aref", a, b)?;
                Value::Number((4096.0 * ratio).floor().clamp(0.0, 4095.0))
            }
            // In ns, from the first edge of x to the first edge of y
            "delay" => {
                let (x, y) = n.split_once('>').ok_or_else(|| format!("invalid measure {what}"))?;
                let first = |n| Ok::<_, Box<dyn std::error::Error + Send + Sync>>(self.edges(n, a, b)?.first().map(|e| e.0));
                Value::Number(first(x)?.zip(first(y)?).map_or(f64::INFINITY, |(x, y)| (y - x) * 1e9))
            }
            "uart" => Value::Text(self.uart(n, a, b)?),
            "sent" => Value::Text(self.sent(n, a, b)?),
            "canbits" => {
                let bits: Result<String> = (0..CAN_BITS.len()).map(|k| {
                    let t = CAN_START + (k as f64 + 0.8) * CAN_BIT;
                    Ok(if self.at(n, t)? > middle(n) { '1' } else { '0' })
                }).collect();
                Value::Text(bits?)
            }
            _ => return Err(format!("unknown measure {what}").into()),
        })
    }

    fn uart(&self, n: &str, a: f64, b: f64) -> Result<String> {
        const BIT: f64 = 1.0 / UART_BAUD;
        let (mut out, mut free) = (String::new(), a);
        let end = self.time[self.time.len() - 1];
        for start in self.falls(n, a, b)? {
            if start < free || start + 9.5 * BIT > end {
                continue;
            }
            let bits: Vec<bool> = (0..10).map(|k| Ok(self.at(n, start + (f64::from(k) + 0.5) * BIT)? > middle(n)))
                .collect::<Result<_>>()?;
            if bits[0] || !bits[9] {
                out += "<framing>";
            } else {
                out.push(char::from((0..8).map(|k| u8::from(bits[k + 1]) << k).sum::<u8>()));
            }
            free = start + 9.5 * BIT;
        }
        Ok(out)
    }

    fn sent(&self, n: &str, a: f64, b: f64) -> Result<String> {
        let falls = self.falls(n, a, b)?;
        let gaps: Vec<f64> = falls.windows(2).map(|w| w[1] - w[0]).collect();
        if gaps.len() < 9 {
            return Ok("missing".into());
        }
        // The first gap is the synchronization pulse, which gives the tick.
        let tick = gaps[0] / 56.0;
        let nibbles: Vec<i32> = gaps[1..9].iter().map(|g| (g / tick).round() as i32 - 12).collect();
        if nibbles.iter().any(|n| !(0..16).contains(n)) {
            return Ok("invalid".into());
        }
        let nibbles: Vec<u8> = nibbles.iter().map(|&n| n as u8).collect();
        if sent_crc(&nibbles[1..7]) != nibbles[7] {
            return Ok("invalid".into());
        }
        Ok(hex(&nibbles))
    }
}

pub fn hex(nibbles: &[u8]) -> String {
    nibbles.iter().map(|n| format!("{n:X}")).collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn square() -> Recording {
        // 1 V from 1 to 3 s, and from 5 to 7 s, and from 9 s
        let steps = [(0.0, 0.0), (1.0, 1.0), (3.0, 0.0), (5.0, 1.0), (7.0, 0.0), (9.0, 1.0), (10.0, 1.0)];
        let (mut time, mut wave, mut last) = (vec![], vec![], 0.0);
        for (t, v) in steps {
            time.extend([t, t + 1e-6]);
            wave.extend([last, v]);
            last = v;
        }
        Recording { time, signals: HashMap::from([("q_x".to_string(), wave)]) }
    }

    #[test]
    fn square_wave() {
        let r = square();
        let number = |what| match r.measure(what, 0.0, 10.0).unwrap() {
            Value::Number(x) => x,
            Value::Text(t) => panic!("{t}"),
        };
        assert!((number("freq:q_x") - 0.25).abs() < 1e-9);
        assert!((number("duty:q_x") - 0.5).abs() < 1e-9);
        assert_eq!(number("edges:q_x"), 5.0);
        assert_eq!(number("pp:q_x"), 1.0);
        assert!((number("mean:q_x") - 0.5).abs() < 1e-5);
        assert!(r.measure("edges:q_y", 0.0, 1.0).is_err());
    }
}
