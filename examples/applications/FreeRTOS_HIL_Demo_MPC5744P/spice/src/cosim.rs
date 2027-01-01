//! Closes the loop: the firmware on e200-rs, the board and its harness on spice-rs.
//!
//! Each quantum the MCU runs first. The circuit then runs the same time with
//! what the pads drove. What the input buffers of the circuit see goes back to
//! the pads: edges one quantum later, each at its own time, and the voltages of
//! the ADC pads at the start of the next quantum. No output reaches an input but
//! through the circuit.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::fs::{self, File};
use std::io::{BufWriter, Write};
use std::path::{Path, PathBuf};
use std::time::Instant;

use e200_debug::Firmware;
use regex::Regex;
use sim_board::Bench;
use sim_kernel::SimTime;
use sim_mcu::control::{BootMode, CanFrame, DeviceConfig, Fidelity, Limits, SimConfig, SimControl, StopReason};
use sim_nets::{Drive, Level, Logic, Strength};
use spice_rs::netlist::read_netlist;

use crate::board::Board;
use crate::generate::{ANALYZER, from_wires, harness, node, pinmux, wires};
use crate::parts::{self, Parts, Place};
use crate::split::{Part, split};
use crate::xcp::{Bus, Xcp};
use crate::{Result, format_g};

pub const QUANTUM_US: u64 = 20;
const DEVICE: &str = "dut";
const SOURCE: &str = "spice";
const CAN_NETWORK: &str = "dut.CAN0";
/// Translators without anything on either side in this harness.
const IDLE: [&str; 5] = ["xu103_", "xu104_", "xu22_", "xu19_3", "xu19_4"];
/// Tests whose peripheral has no model in e200-rs.
const NO_MODEL: &str = "HIL-SENT-";
/// A pad changes its drive in this time.
const EDGE: f64 = 2e-9;
const PS: f64 = 1e-12;
/// e200-rs converts against this voltage.
const ADC_REFERENCE_UV: f64 = 3.3e6;
/// A smaller change of an ADC pad is not passed on: an eighth of a count.
const ADC_STEP_UV: i64 = 100;

pub struct Options {
    pub elf: PathBuf,
    pub a2l: PathBuf,
    pub select: Option<u32>,
    /// Parts of hardware/harness.csv to leave out.
    pub without: Vec<String>,
    /// More SPICE lines.
    pub faults: Vec<String>,
    pub pot: f64,
    pub quantum_us: u64,
    pub csv: Option<PathBuf>,
    /// Variables of the A2L to print after the tests.
    pub read: Vec<String>,
    /// Calibrations to set before the tests, as NAME=VALUE.
    pub write: Vec<String>,
    /// Do not split the circuit.
    pub whole: bool,
}

/// The board with its harness, without the parts that cannot switch here.
///
/// Every edge of a PWM output takes dozens of time steps, so each part counts. The looser tolerances move the ADC voltages by 2 uV.
fn netlist(root: &Path, options: &Options) -> Result<String> {
    let mut parts = wires(root)?;
    if let Some(id) = options.without.iter().find(|id| !parts.iter().any(|w| w.id == **id)) {
        return Err(format!("harness.csv has no {id}").into());
    }
    parts.retain(|w| !options.without.contains(&w.id) && w.kind != "module");
    let parts: Vec<_> = from_wires(&parts)?.into_iter()
        .filter(|p| !matches!(p.kind.as_str(), "sn65hvd230" | "can_station")).collect();

    let comms = fs::read_to_string(root.join("board/comms.cir"))?;
    let comms: HashSet<&str> = comms.lines().filter(|l| !l.is_empty()).collect();
    let mut out = vec!["* co-simulation".to_string()];
    let (mut pot, mut tolerances) = (false, false);
    for (n, line) in read_netlist(&root.join("devkit.cir"))?.lines().enumerate() {
        let lower = line.to_lowercase();
        if comms.contains(line) {
            continue;
        } else if IDLE.iter().any(|name| lower.starts_with(name)) {
            // A floating header pin still needs a path to ground.
            let pin = line.split_whitespace().nth(2).ok_or_else(|| format!("unexpected line: {line}"))?;
            out.push(format!("R_idle{n} {pin} 0 1G"));
        } else if lower.starts_with(".param pot=") {
            pot = true;
            out.push(format!(".param pot={}", format_g(options.pot.clamp(0.0, 1.0))));
        } else if lower.starts_with(".options ") {
            tolerances = true;
            out.push(format!("{line} reltol=1e-2 abstol=1u"));
        } else {
            out.push(line.to_string());
        }
    }
    if !pot || !tolerances {
        return Err("devkit.cir: .param pot or .options is missing".into());
    }
    out.extend(harness(&parts, "hardware/harness.csv", &[])?);
    out.extend(options.faults.iter().cloned());
    out.extend([".tran 1u 1000 0 20u".into(), ".end".into()]);
    Ok(out.join("\n") + "\n")
}

/// A pad of the MCU, in both simulators.
struct Pad {
    /// Its name in e200-rs.
    endpoint: String,
    channel: u32,
    /// Sources of the circuit for the drive and the weak pull.
    drive: Place,
    pull: Place,
    /// 1 high, -1 low, 0 none.
    driven: f64,
    pulled: f64,
    /// Node of the input buffer, or for an analog pad of the voltage.
    input: Place,
    analog: bool,
    high: bool,
    /// The last voltage that was passed on.
    microvolts: Option<i64>,
}

fn sign(level: Level) -> f64 {
    match level {
        Level::High => 1.0,
        Level::Low => -1.0,
        Level::Unknown | Level::Analog(_) => 0.0,
    }
}

/// The file of `--csv`. The parts of the circuit have time steps of their own.
struct Trace {
    file: BufWriter<File>,
    nodes: Vec<Place>,
    row: Vec<f64>,
}

struct Loop<'b> {
    sim: Bench,
    circuit: Parts<'b>,
    pads: Vec<Pad>,
    channels: HashMap<u32, usize>,
    reference: Place,
    /// The inputs of each part, and what they read at its last time step.
    inputs: Vec<Vec<(usize, f64)>>,
    /// Present value of the sources that have changed. All start at 0 V.
    levels: HashMap<Place, f64>,
    quantum: u64,
    edges: u64,
    frames: u64,
    csv: Option<Trace>,
}

impl<'b> Loop<'b> {
    fn new(root: &Path, mut sim: Bench, circuit: Parts<'b>, options: &Options) -> Result<Self> {
        let rows = pinmux(root)?;
        let mut seen = HashSet::new();
        let mut pads = Vec::new();
        for r in rows.iter().filter(|r| seen.insert(r.pad.as_str())) {
            let p = r.pad.to_lowercase();
            // The ground sense is an ADC input too.
            let analog = r.direction == "analog" || r.pad == "PE7";
            // The potentiometer of the board definition gives way to that of the circuit.
            let endpoint = format!("{DEVICE}.{}", if r.header == "RV1" { "RV1" } else { &r.pad });
            pads.push(Pad {
                channel: sim.capture(std::slice::from_ref(&endpoint))?[0],
                endpoint,
                drive: circuit.source(&format!("vg_{p}"))?,
                pull: circuit.source(&format!("vp_{p}"))?,
                driven: 0.0,
                pulled: 0.0,
                input: circuit.signal(&if analog { p } else { format!("q_{p}") })?,
                analog,
                high: false,
                microvolts: None,
            });
        }
        let csv = match &options.csv {
            Some(path) => {
                let nodes: Vec<String> = ANALYZER.iter().map(|pin| node(pin)).chain(["j6_4", "j6_20", "j6_18", "pb9", "pb10", "pb11", "pe12"].map(String::from)).collect();
                let mut file = BufWriter::new(File::create(path).map_err(|e| format!("{}: {e}", path.display()))?);
                writeln!(file, "time,{}", nodes.join(","))?;
                let nodes = nodes.iter().map(|n| circuit.signal(n)).collect::<Result<Vec<_>>>()?;
                Some(Trace { file, row: nodes.iter().map(|&n| circuit.value(n)).collect(), nodes })
            }
            None => None,
        };
        let reference = circuit.signal("vdd_aref")?;
        let mut inputs = vec![Vec::new(); circuit.len()];
        for (i, p) in pads.iter().enumerate().filter(|(_, p)| !p.analog) {
            inputs[p.input.0].push((i, circuit.value(p.input)));
        }
        let mut this = Self {
            channels: pads.iter().enumerate().map(|(i, p)| (p.channel, i)).collect(),
            inputs,
            sim, circuit, pads, reference, csv,
            levels: HashMap::new(),
            quantum: options.quantum_us * 1_000_000,
            edges: 0,
            frames: 0,
        };
        for i in 0..this.pads.len() {
            this.pads[i].high = this.circuit.value(this.pads[i].input) > 0.5;
            if !this.pads[i].analog {
                this.give_level(i, None)?;
            }
        }
        this.give_voltages()?;
        Ok(this)
    }

    /// Pass the level that a pad sees to the MCU, or release a pad that is an output.
    fn give_level(&mut self, pad: usize, at: Option<SimTime>) -> Result<()> {
        let p = &self.pads[pad];
        let drive = if p.driven != 0.0 { Drive::Released } else { Drive::strong(p.high) };
        Ok(self.sim.drive(SOURCE, &p.endpoint, drive, at)?)
    }

    fn give_voltages(&mut self) -> Result<()> {
        let circuit = &self.circuit;
        for p in self.pads.iter_mut().filter(|p| p.analog) {
            // The ADC of the MCU model has a fixed reference, so it gets the same ratio.
            let uv = (ADC_REFERENCE_UV * (circuit.value(p.input) / circuit.value(self.reference)).clamp(0.0, 1.0)).round() as i64;
            if p.microvolts.is_none_or(|old| (uv - old).abs() >= ADC_STEP_UV) {
                p.microvolts = Some(uv);
                self.sim.drive(SOURCE, &p.endpoint, Drive::analog(uv), None)?;
            }
        }
        Ok(())
    }

    /// The steps of the pads' sources in the quantum that the MCU has just run: source, time, value.
    fn pad_steps(&mut self) -> Result<Vec<(Place, u64, f64)>> {
        let mut steps = Vec::new();
        loop {
            let batch = self.sim.edges(self.edges, 1 << 16);
            if batch.lost > 0 {
                return Err(format!("{} pad edges were lost", batch.lost).into());
            }
            self.edges = batch.next;
            if batch.edges.is_empty() {
                break;
            }
            for e in &batch.edges {
                let Some(&i) = self.channels.get(&e.channel) else { continue };
                let p = &mut self.pads[i];
                // At an input it is the level that came from here.
                if p.driven == 0.0 {
                    continue;
                }
                let drive = match e.logic {
                    Logic::High => 1.0,
                    Logic::Low => -1.0,
                    Logic::HighZ | Logic::Unknown => 0.0,
                };
                if drive != 0.0 {
                    p.driven = drive;
                    steps.push((p.drive, e.time.0, drive));
                }
            }
        }
        // Which pads are outputs, and their pulls, as of now: a change shows at the end of its quantum.
        let now = self.sim.now();
        for i in 0..self.pads.len() {
            let (driven, pulled) = match self.sim.observe(&self.pads[i].endpoint)?.pad_drive {
                Some(Drive::Active { level, strength: Strength::Weak }) => (0.0, sign(level)),
                Some(Drive::Active { level, .. }) => (sign(level), 0.0),
                _ => (0.0, 0.0),
            };
            let p = &mut self.pads[i];
            if pulled != p.pulled {
                p.pulled = pulled;
                steps.push((p.pull, now.0, pulled));
            }
            if driven != p.driven {
                let turned = (driven == 0.0) != (p.driven == 0.0);
                p.driven = driven;
                steps.push((p.drive, now.0, driven));
                if turned && !p.analog {
                    self.give_level(i, None)?;
                }
            }
        }
        Ok(steps)
    }

    /// Run both simulators for one quantum.
    fn advance(&mut self) -> Result<()> {
        let start = self.circuit.time();
        let until = SimTime(self.sim.now().0 + self.quantum);
        match self.sim.run_until(until)? {
            StopReason::TimeReached => {}
            stop => return Err(format!("the MCU stopped at {:.6} s: {stop:?}", self.now()).into()),
        }

        let mut waves: BTreeMap<Place, Vec<(f64, f64)>> = BTreeMap::new();
        for (source, time, value) in self.pad_steps()? {
            let old = self.levels.insert(source, value).unwrap_or(0.0);
            let wave = waves.entry(source).or_insert_with(|| vec![(start, old)]);
            let (last, level) = wave[wave.len() - 1];
            // Steps at the same time follow each other, so that the last one wins.
            let t = (time as f64 * PS).max(last + EDGE / 2.0);
            wave.extend([(t, level), (t + EDGE, value)]);
        }
        for (source, pairs) in waves {
            self.circuit.set_waveform(source, pairs)?;
        }

        let (pads, inputs, trace) = (&mut self.pads, &mut self.inputs, self.csv.as_ref());
        let (mut crossings, mut traced) = (Vec::new(), Vec::new());
        let mut last = vec![start; inputs.len()];
        self.circuit.run_until(until.0 as f64 * PS, |part, t, values| {
            for (i, before) in &mut inputs[part] {
                let p = &mut pads[*i];
                let (a, b) = (*before, values[p.input.1]);
                *before = b;
                if (b > 0.5) != p.high {
                    p.high = !p.high;
                    let fraction = if a == b { 1.0 } else { ((0.5 - a) / (b - a)).clamp(0.0, 1.0) };
                    if p.driven == 0.0 {
                        crossings.push((last[part] + fraction * (t - last[part]), *i, p.high));
                    }
                }
            }
            last[part] = t;
            if let Some(trace) = trace {
                traced.extend(trace.nodes.iter().enumerate().filter(|(_, n)| n.0 == part).map(|(i, n)| (t, i, values[n.1])));
            }
        })?;
        if let Some(Trace { file, row, .. }) = &mut self.csv {
            traced.sort_by(|a, b| a.0.total_cmp(&b.0));
            for step in traced.chunk_by(|a, b| a.0 == b.0) {
                for &(_, i, value) in step {
                    row[i] = value;
                }
                let text: String = row.iter().map(|v| format!(",{v:.5e}")).collect();
                writeln!(file, "{:.9e}{text}", step[0].0)?;
            }
        }
        crossings.sort_by(|a, b| a.0.total_cmp(&b.0).then(a.1.cmp(&b.1)));
        for (t, i, high) in crossings {
            let at = SimTime(((t / PS).round() as u64 + self.quantum).max(until.0));
            self.sim.drive(SOURCE, &self.pads[i].endpoint, Drive::strong(high), Some(at))?;
        }
        self.give_voltages()
    }
}

impl Bus for Loop<'_> {
    fn send(&mut self, id: u32, data: &[u8]) -> Result<()> {
        Ok(self.sim.can_send(CAN_NETWORK, CanFrame {
            time: SimTime(0),
            id,
            extended: false,
            remote: false,
            fd: false,
            brs: false,
            esi: false,
            data: data.to_vec(),
            source: "external".into(),
        })?)
    }

    fn receive(&mut self, id: u32) -> Result<Option<Vec<u8>>> {
        loop {
            let batch = self.sim.can_frames(CAN_NETWORK, self.frames, 1)?;
            self.frames = batch.next;
            match batch.frames.into_iter().next() {
                Some(frame) if frame.id == id => return Ok(Some(frame.data)),
                Some(_) => {}
                None => break,
            }
        }
        self.advance()?;
        Ok(None)
    }

    fn now(&self) -> f64 {
        self.sim.now().0 as f64 * PS
    }
}

/// Id, name and unit of the board's own tests, in the order of their bits.
fn target_tests(root: &Path) -> Result<Vec<(String, String, String)>> {
    let text = fs::read_to_string(root.join("../host/hil_tests.py"))?;
    let row = Regex::new(r#"Test\("([^"]+)", "([^"]+)", "([^"]*)"\)"#)?;
    Ok(row.captures_iter(&text).map(|m| (m[1].to_string(), m[2].to_string(), m[3].to_string())).collect())
}

/// Look every 10 ms of the board whether `name` is good, for at most `timeout` seconds of the board.
fn wait<B: Bus>(xcp: &mut Xcp<B>, name: &str, timeout: f64, good: impl Fn(f64) -> bool) -> Result<bool> {
    let end = xcp.bus.now() + timeout;
    loop {
        if xcp.read(name)?.first().is_some_and(|v| good(*v)) {
            return Ok(true);
        }
        let next = xcp.bus.now() + 0.01;
        if next > end {
            return Ok(false);
        }
        while xcp.bus.now() < next {
            xcp.bus.receive(crate::xcp::ANSWER_ID)?;
        }
    }
}

/// Let the firmware run its tests, and print their results.
fn run_tests<B: Bus>(root: &Path, options: &Options, bus: &mut B) -> Result<bool> {
    let tests = target_tests(root)?;
    let all = ((1u64 << tests.len()) - 1) as u32;
    let mut mask = options.select.unwrap_or(all) & all;
    for (n, (id, name, _)) in tests.iter().enumerate() {
        if mask >> n & 1 == 1 && id.starts_with(NO_MODEL) {
            println!("SKIPPED  {id:<13} {name}: no model in e200-rs, see 'devkit-spice test'");
            mask &= !(1 << n);
        }
    }
    if mask == 0 {
        return Err("no test is left to run".into());
    }
    let mut xcp = Xcp::new(bus, &options.a2l)?;
    xcp.connect()?;
    // A wire takes one quantum, and the answer to a fault comes back over another.
    let limit = xcp.read("FAULT_ResponseLimit_us")?[0] + 2.0 * options.quantum_us as f64;
    xcp.write("FAULT_ResponseLimit_us", limit)?;
    for text in &options.write {
        let (name, value) = text.split_once('=').ok_or_else(|| format!("--write {text}: NAME=VALUE is needed"))?;
        xcp.write(name, value.parse()?)?;
    }
    if !wait(&mut xcp, "HIL_Armed", 3.0, |v| v == 1.0)? {
        println!("FAIL     HIL-ARM       The strap J1-12 to J2-13 arms the board");
        return Ok(false);
    }
    xcp.write("HIL_TestSelect", f64::from(mask))?;
    let runs = xcp.read("HIL_RunCount")?[0];
    xcp.write("HIL_Command", 1.0)?;
    if !wait(&mut xcp, "HIL_RunCount", 5.0, |v| v == runs + 1.0)? {
        println!("FAIL     HIL-RUN       The board starts its tests");
        return Ok(false);
    }
    const RUNNING: f64 = 2.0;
    let mut good = wait(&mut xcp, "HIL_State", 120.0, |v| v != RUNNING)?;
    let (results, values) = (xcp.read("HIL_TestResult")?, xcp.read("HIL_TestValue")?);
    for (n, (id, name, unit)) in tests.iter().enumerate().filter(|(n, _)| mask >> n & 1 == 1) {
        let result = match results.get(n).map(|r| *r as u32) {
            Some(1) => "PASS",
            Some(2) => "FAIL",
            Some(3) => "SKIPPED",
            _ => "NOT RUN",
        };
        good &= result == "PASS";
        let value = values.get(n).map_or(String::new(), |v| format_g(*v));
        println!("{result:<8} {id:<13} {name:<42} {value} {unit}");
    }
    for name in &options.read {
        let values: Vec<String> = xcp.read(name)?.into_iter().map(format_g).collect();
        println!("{name} = {}", values.join(" "));
    }
    Ok(good)
}

/// Run the firmware's tests against the circuit. True if all pass.
pub fn run(root: &Path, options: &Options) -> Result<bool> {
    let circuit = netlist(root, options)?;
    let firmware = fs::read(&options.elf).map_err(|e| format!("{}: {e}", options.elf.display()))?;
    let firmware = Firmware::parse(&firmware).map_err(|e| format!("{}: {e}", options.elf.display()))?;
    let mut sim = Bench::new(SimConfig {
        devices: vec![DeviceConfig {
            name: DEVICE.into(),
            device: "MPC5744P".into(),
            revision: String::new(),
            package: None,
            board: Some("DEVKIT-MPC5744P-rev-E1".into()),
            jumpers: vec![],
            watchdog: true,
            crystals: vec![],
            environment: vec![],
            lockstep: Default::default(),
        }],
        fidelity: Fidelity::InstructionTimed,
        // Stop at anything without a model, and name it.
        strict: true,
        allow_unmodeled: vec![],
        limits: Limits::default(),
    })?;
    sim.load(DEVICE, &firmware.image, BootMode::BootHeader)?;
    let parts = if options.whole {
        vec![Part { netlist: circuit, rails: vec![] }]
    } else {
        let power = fs::read_to_string(root.join("board/power.cir"))?;
        // U26 pulls at the boot pins, which are signals.
        split(&circuit, &power.lines().filter(|l| !l.starts_with("SU26")).collect())?
    };
    let mut boards: Vec<Board> = parts::boards(&parts)?;
    let mut both = Loop::new(root, sim, Parts::start(&parts, &mut boards)?, options)?;
    let begin = Instant::now();
    let good = run_tests(root, options, &mut both)?;
    for r in both.sim.resets() {
        println!("The MCU was reset {} times: {}, {}", r.count, r.kind, r.cause);
    }
    println!("{:.3} s on the board in {:.0} s", both.now(), begin.elapsed().as_secs_f64());
    Ok(good)
}
