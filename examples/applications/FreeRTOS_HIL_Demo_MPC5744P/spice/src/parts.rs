//! Runs the parts of a split circuit side by side.
//!
//! In each quantum the signal parts see the supplies move as they did in the
//! quantum before, and the power circuit gets the mean current that they drew.
//! A part sleeps while nothing in it moves, so its own clock falls behind.

use std::collections::HashMap;

use spice_rs::analysis::transient::Transient;
use spice_rs::waveform::Waveform;

use crate::board::Board;
use crate::split::Part;
use crate::Result;

/// A part sleeps once no node moves by more in a quantum, in volts.
const SETTLED: f64 = 2e-7;
/// Smaller changes of a rail (V) and of its load (A) are not passed on.
const RAIL_STEP: f64 = 5e-5;
const LOAD_STEP: f64 = 2e-4;

/// A node or a source: its part and its index there.
pub type Place = (usize, usize);

/// Parse the parts and find their operating points, the power circuit first.
pub fn boards(parts: &[Part]) -> Result<Vec<Board>> {
    let mut boards: Vec<Board> = Vec::new();
    let mut voltages: HashMap<&str, f64> = HashMap::new();
    for part in parts {
        let (title, rest) = part.netlist.split_once('\n').unwrap_or_default();
        let given: String = part.rails.iter()
            .filter_map(|r| voltages.get(r.as_str()).map(|v| format!(".param rail_{r}={v:.9e}\n"))).collect();
        let mut board = Board::new(&format!("{title}\n{given}{rest}")).map_err(|e| format!("{title}: {e}"))?;
        if boards.is_empty() && parts.len() > 1 {
            let run = board.start()?;
            let values = run.values().to_vec();
            drop(run);
            for rail in &part.rails {
                voltages.insert(rail, values[board.signal(rail)?]);
            }
            // A circuit starts once, so the run gets a fresh one.
            board = Board::new(&format!("{title}\n{given}{rest}"))?;
        }
        boards.push(board);
    }
    Ok(boards)
}

struct Rail {
    /// Place in `Parts::rails`.
    number: usize,
    source: usize,
    current: usize,
    node: usize,
    voltage: f64,
    /// What the part drew in the last quantum, on average.
    load: f64,
}

struct Running<'b> {
    run: Transient<'b>,
    /// Time of the board minus the time of this part.
    offset: f64,
    rails: Vec<Rail>,
    /// Numbers of the equations that are voltages.
    nodes: Vec<usize>,
    /// The values one quantum ago.
    old: Vec<f64>,
    asleep: bool,
    driven: bool,
}

/// A rail in the power circuit.
struct Supply {
    node: usize,
    load_source: usize,
    load: f64,
}

pub struct Parts<'b> {
    parts: Vec<Running<'b>>,
    supplies: Vec<Supply>,
    signals: HashMap<String, Place>,
    sources: HashMap<String, Place>,
    time: f64,
}

impl<'b> Parts<'b> {
    pub fn start(parts: &[Part], boards: &'b mut [Board]) -> Result<Self> {
        let (mut signals, mut sources) = (HashMap::new(), HashMap::new());
        let (mut running, mut supplies) = (Vec::new(), Vec::new());
        for (n, (part, board)) in parts.iter().zip(boards).enumerate() {
            // The power circuit is first, so its own names win.
            for (name, &i) in board.signals() {
                signals.entry(name.clone()).or_insert((n, i));
            }
            for (name, &i) in board.devices() {
                sources.entry(name.clone()).or_insert((n, i));
            }
            let mut rails = Vec::new();
            if n == 0 {
                for rail in &part.rails {
                    supplies.push(Supply {
                        node: board.signal(rail)?,
                        load_source: board.source(&format!("vload_{rail}"))?,
                        load: 0.0,
                    });
                }
            }
            for rail in part.rails.iter().filter(|_| n > 0) {
                rails.push(Rail {
                    number: parts[0].rails.iter().position(|r| r == rail).ok_or("an unknown rail")?,
                    source: board.source(&format!("vrail_{rail}"))?,
                    current: board.signal(&format!("vrail_{rail}#"))?,
                    node: board.signal(rail)?,
                    voltage: 0.0,
                    load: 0.0,
                });
            }
            let nodes = board.signals().iter().filter(|(name, _)| !name.ends_with("#branch")).map(|(_, &i)| i).collect();
            let run = board.start().map_err(|e| format!("part {n}: {e}"))?;
            let old = run.values().to_vec();
            for r in &mut rails {
                r.load = -old[r.current];
                r.voltage = old[r.node];
            }
            running.push(Running { run, offset: 0.0, rails, nodes, old, asleep: false, driven: false });
        }
        Ok(Self { parts: running, supplies, signals, sources, time: 0.0 })
    }

    pub fn len(&self) -> usize {
        self.parts.len()
    }

    /// The place of a node, or of the current through a voltage source when `name` ends in `#`.
    pub fn signal(&self, name: &str) -> Result<Place> {
        let key = if name.ends_with('#') { format!("{name}branch") } else { name.to_string() };
        self.signals.get(&key).copied().ok_or_else(|| format!("no node {name} in the circuit").into())
    }

    pub fn source(&self, name: &str) -> Result<Place> {
        self.sources.get(name).copied().ok_or_else(|| format!("no source {name} in the circuit").into())
    }

    pub fn value(&self, (part, equation): Place) -> f64 {
        self.parts[part].run.values()[equation]
    }

    pub fn time(&self) -> f64 {
        self.time
    }

    /// Give a source a new course from now on, at times of the board.
    pub fn set_waveform(&mut self, (part, source): Place, mut pairs: Vec<(f64, f64)>) -> Result<()> {
        let p = &mut self.parts[part];
        p.wake(self.time);
        for (t, _) in &mut pairs {
            *t -= p.offset;
        }
        Ok(p.run.set_waveform(source, Waveform::Pwl { pairs })?)
    }

    /// Run all parts to `until`. `accept` gets each time step: part, time of the board, values.
    pub fn run_until(&mut self, until: f64, mut accept: impl FnMut(usize, f64, &[f64])) -> Result<()> {
        let start = self.time;
        let split = self.parts.len() > 1;
        // The signal parts first: the power circuit needs what they drew.
        let order = (usize::from(split)..self.parts.len()).chain(split.then_some(0));
        for n in order {
            if n == 0 && split {
                self.pass_loads(until)?;
            }
            let p = &mut self.parts[n];
            if p.asleep {
                continue;
            }
            let (offset, rails) = (p.offset, &p.rails);
            let mut last = start;
            let mut drawn: Vec<(f64, f64)> = rails.iter().map(|r| (0.0, -p.run.values()[r.current])).collect();
            p.run.run_until(until - offset, |t, values| {
                let t = t + offset;
                for (r, (charge, before)) in rails.iter().zip(&mut drawn) {
                    let now = -values[r.current];
                    *charge += 0.5 * (*before + now) * (t - last);
                    *before = now;
                }
                last = t;
                accept(n, t, values);
            }).map_err(|e| format!("circuit part {n}, at {last:.6} s: {e}"))?;
            if last > start {
                for (r, (charge, _)) in p.rails.iter_mut().zip(&drawn) {
                    r.load = charge / (last - start);
                }
            }
            let values = p.run.values();
            p.asleep = split && !p.driven && p.nodes.iter().all(|&i| (values[i] - p.old[i]).abs() < SETTLED);
            p.driven = false;
            p.old.copy_from_slice(values);
        }
        self.time = until;
        if split {
            self.pass_rails(until, until - start)?;
        }
        Ok(())
    }

    /// Give the mean currents of this quantum to the power circuit.
    fn pass_loads(&mut self, until: f64) -> Result<()> {
        let mut loads = vec![0.0; self.supplies.len()];
        for r in self.parts.iter().flat_map(|p| &p.rails) {
            loads[r.number] += r.load;
        }
        for (supply, load) in self.supplies.iter_mut().zip(loads) {
            if (load - supply.load).abs() > LOAD_STEP {
                let course = vec![(self.time, supply.load), (until, load)];
                supply.load = load;
                let p = &mut self.parts[0];
                p.wake(self.time);
                p.run.set_waveform(supply.load_source, Waveform::Pwl {
                    pairs: course.into_iter().map(|(t, v)| (t - p.offset, v)).collect(),
                })?;
            }
        }
        Ok(())
    }

    /// Let the rails of the signal parts follow those of the power circuit in the next quantum.
    fn pass_rails(&mut self, now: f64, quantum: f64) -> Result<()> {
        let (power, others) = self.parts.split_at_mut(1);
        let values = power[0].run.values();
        for p in others {
            for i in 0..p.rails.len() {
                let (new, old) = (values[self.supplies[p.rails[i].number].node], p.rails[i].voltage);
                if (new - old).abs() > RAIL_STEP {
                    p.wake(now);
                    p.rails[i].voltage = new;
                    let pairs = vec![(now - p.offset, old), (now - p.offset + quantum, new)];
                    p.run.set_waveform(p.rails[i].source, Waveform::Pwl { pairs })?;
                }
            }
        }
        Ok(())
    }
}

impl Running<'_> {
    /// Let the clock of a sleeping part go on from `now`.
    fn wake(&mut self, now: f64) {
        if self.asleep {
            self.offset = now - self.run.time();
            self.asleep = false;
        }
        self.driven = true;
    }
}
