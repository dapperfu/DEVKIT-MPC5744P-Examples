//! Runs the scenarios of scenarios.toml.

use std::collections::{BTreeSet, HashMap, VecDeque};
use std::fs;
use std::path::Path;
use std::sync::Mutex;
use std::sync::mpsc;
use std::thread;

use regex::Regex;
use serde::Deserialize;
use spice_rs::netlist::read_netlist;

use crate::board::Board;
use crate::measure::{Recording, Value, hex, nodes};
use crate::stimulus::{CAN_BITS, Step, pwl, sent_frame, sources};
use crate::{Result, format_g};

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
struct Scenario {
    #[serde(skip)]
    id: String,
    name: String,
    harness: String,
    duration_us: f64,
    max_step_us: Option<f64>,
    #[serde(default)]
    stimuli: Vec<String>,
    #[serde(default)]
    event: Vec<Event>,
    #[serde(default)]
    param: HashMap<String, f64>,
    #[serde(default)]
    replace: HashMap<String, String>,
    #[serde(default)]
    extra: Vec<String>,
    expect: Vec<Expect>,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
struct Event {
    time_us: f64,
    action: String,
    component: Option<String>,
    node: Option<String>,
    value: Option<f64>,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
struct Expect {
    measure: String,
    from_us: Option<f64>,
    to_us: Option<f64>,
    value: Option<f64>,
    tol: Option<f64>,
    min: Option<f64>,
    max: Option<f64>,
    equals: Option<String>,
    not_equals: Option<String>,
}

struct Check {
    good: bool,
    text: String,
}

fn load(root: &Path) -> Result<Vec<Scenario>> {
    let text = fs::read_to_string(root.join("scenarios.toml"))?;
    let table: toml::Table = toml::from_str(&text)?;
    table.into_iter().map(|(id, value)| {
        let s: Scenario = value.try_into().map_err(|e| format!("scenarios.toml: {id}: {e}"))?;
        Ok(Scenario { id, ..s })
    }).collect()
}

/// The names that `equals` may use for what the stimuli send.
fn expected(name: &str) -> String {
    match name {
        "CAN_BITS" => CAN_BITS.to_string(),
        "SENT_0" => hex(&sent_frame(0)),
        "SENT_1" => hex(&sent_frame(1)),
        "SENT_2" => hex(&sent_frame(2)),
        _ => name.to_string(),
    }
}

impl Scenario {
    /// Everything the scenario measures, and what the measures need.
    fn signals(&self) -> BTreeSet<&str> {
        self.expect.iter().flat_map(|e| nodes(&e.measure)).chain(["vdd_aref", "inrst"]).collect()
    }

    /// The scenario as one netlist without includes.
    fn netlist(&self, root: &Path) -> Result<String> {
        let mut text = read_netlist(&root.join("devkit.cir"))?;
        text += &read_netlist(&root.join(format!("harness/{}.cir", self.harness)))?;

        let mut values: HashMap<String, String> = HashMap::new();
        for name in &self.stimuli {
            values.extend(sources(name)?);
        }
        let mut extra = self.extra.clone();
        let mut levels: HashMap<String, Vec<Step>> = HashMap::new();
        for (n, e) in self.event.iter().enumerate() {
            let t = e.time_us * 1e-6;
            let missing = |what: &str| format!("{}: {} without {what}", self.id, e.action);
            let component = || e.component.as_ref().map(|c| c.to_lowercase()).ok_or_else(|| missing("component"));
            match e.action.as_str() {
                action @ ("open_circuit" | "close_circuit") => {
                    let level = if action == "close_circuit" { 1.0 } else { 0.0 };
                    levels.entry(format!("vsw_{}", component()?)).or_insert_with(|| vec![(0.0, 1.0)]).push((t, level));
                }
                "set" => levels.entry(component()?).or_default().push((t, e.value.ok_or_else(|| missing("value"))?)),
                action @ ("short_to_ground" | "short_to_3v3") => {
                    let node = e.node.as_ref().ok_or_else(|| missing("node"))?;
                    let to = if action == "short_to_ground" { "0" } else { "v3v3_sr2" };
                    extra.push(format!("Vflt{n} flt{n} 0 {}", pwl(&[(0.0, 0.0), (t, 1.0)])));
                    extra.push(format!("Sflt{n} {node} {to} flt{n} 0 SW_ON"));
                }
                action => return Err(format!("{}: unknown action {action}", self.id).into()),
            }
        }
        values.extend(levels.into_iter().map(|(name, steps)| (name, pwl(&steps))));
        let mut replace: HashMap<String, &String> = self.replace.iter().map(|(k, v)| (k.to_lowercase(), v)).collect();
        let mut parameters = self.param.iter()
            .map(|(name, value)| Ok((name, Regex::new(&format!(r"\b{name}=\S+"))?, format!("{name}={}", format_g(*value)), false)))
            .collect::<Result<Vec<_>>>()?;

        let mut out = vec![format!("* {}: {}", self.id, self.name)];
        for line in text.lines() {
            let word = line.split(' ').next().unwrap_or("").to_lowercase();
            if word == ".param" {
                let mut line = line.to_string();
                for (_, pattern, with, found) in &mut parameters {
                    *found |= pattern.is_match(&line);
                    line = pattern.replace(&line, with.as_str()).into_owned();
                }
                out.push(line);
            } else if let Some(value) = values.remove(&word) {
                let head: Vec<&str> = line.split_whitespace().take(3).collect();
                out.push(format!("{} {value}", head.join(" ")));
            } else if let Some(other) = replace.remove(&word) {
                out.push(other.clone());
            } else {
                out.push(line.to_string());
            }
        }
        let unused: Vec<&str> = values.keys().chain(replace.keys()).map(String::as_str)
            .chain(parameters.iter().filter(|p| !p.3).map(|p| p.0.as_str())).collect();
        if !unused.is_empty() {
            return Err(format!("{}: not in the netlist: {}", self.id, unused.join(", ")).into());
        }
        out.extend(extra);
        out.push(format!(".tran 1u {}u 0 {}u", self.duration_us, self.max_step_us.unwrap_or(20.0)));
        out.push(".end".into());
        Ok(out.join("\n") + "\n")
    }

    fn simulate(&self, netlist: &str) -> Result<Recording> {
        let mut board = Board::new(netlist)?;
        let names: Vec<&str> = self.signals().into_iter().collect();
        let equations = names.iter().map(|n| board.signal(n)).collect::<Result<Vec<_>>>()?;
        let mut waves = vec![Vec::new(); names.len()];
        let mut time = Vec::new();
        let mut run = board.start()?;
        loop {
            time.push(run.time());
            for (wave, &eq) in waves.iter_mut().zip(&equations) {
                wave.push(run.values()[eq]);
            }
            if run.advance().map_err(|e| format!("at {:.4e} s: {e}", run.time()))?.is_none() {
                break;
            }
        }
        // The last call found the end and added nothing.
        Ok(Recording { time, signals: names.iter().map(|n| n.to_string()).zip(waves).collect() })
    }

    fn run(&self, root: &Path, keep: Option<&Path>) -> Result<Vec<Check>> {
        let netlist = self.netlist(root)?;
        if let Some(folder) = keep {
            fs::write(folder.join(format!("{}.cir", self.id)), &netlist)?;
        }
        let recording = self.simulate(&netlist)?;
        if let Some(folder) = keep {
            fs::write(folder.join(format!("{}.csv", self.id)), table(&recording))?;
        }
        self.expect.iter().map(|e| e.check(&recording, self.duration_us)).collect()
    }
}

fn table(r: &Recording) -> String {
    let mut names: Vec<&String> = r.signals.keys().collect();
    names.sort();
    let mut out = names.iter().fold("time".to_string(), |line, n| line + "," + n) + "\n";
    for (i, t) in r.time.iter().enumerate() {
        out += &format!("{t:.9e}");
        for n in &names {
            out += &format!(",{:.6e}", r.signals[*n][i]);
        }
        out.push('\n');
    }
    out
}

impl Expect {
    fn check(&self, r: &Recording, end_us: f64) -> Result<Check> {
        let (a, b) = (self.from_us.unwrap_or(0.0) * 1e-6, self.to_us.unwrap_or(end_us) * 1e-6);
        let got = r.measure(&self.measure, a, b)?;
        let (good, want) = match (&self.equals, &self.not_equals, &got) {
            (Some(want), None, Value::Text(got)) => {
                let want = expected(want);
                (*got == want, format!("'{want}'"))
            }
            (None, Some(other), Value::Text(got)) => {
                let other = expected(other);
                (*got != other, format!("anything but '{other}'"))
            }
            (None, None, Value::Number(got)) => {
                let (low, high) = match (self.value, self.tol) {
                    (Some(value), Some(tol)) => (value - tol, value + tol),
                    (None, None) if self.min.is_some() || self.max.is_some() => {
                        (self.min.unwrap_or(f64::NEG_INFINITY), self.max.unwrap_or(f64::INFINITY))
                    }
                    _ => return Err(format!("{}: needs value and tol, or min or max", self.measure).into()),
                };
                ((low..=high).contains(got), format!("{low:.6} to {high:.6}"))
            }
            _ => return Err(format!("{}: cannot be compared that way", self.measure).into()),
        };
        Ok(Check { good, text: format!("{} = {got}, want {want}", self.measure) })
    }
}

pub fn list(root: &Path) -> Result<()> {
    for s in load(root)? {
        println!("{:<16} {:<9} {}", s.id, s.harness, s.name);
    }
    Ok(())
}

/// Run the scenarios `ids`, or all. True if every check is good.
pub fn run(root: &Path, ids: &[String], verbose: bool, keep: Option<&Path>) -> Result<bool> {
    let mut todo = load(root)?;
    if let Some(id) = ids.iter().find(|id| !todo.iter().any(|s| s.id == **id)) {
        return Err(format!("no scenario {id}").into());
    }
    todo.retain(|s| ids.is_empty() || ids.contains(&s.id));
    if let Some(folder) = keep {
        fs::create_dir_all(folder)?;
    }
    let count = todo.len();
    let mut failed = 0;
    let queue = Mutex::new(VecDeque::from(todo));
    let (sender, results) = mpsc::channel();
    thread::scope(|scope| {
        for _ in 0..thread::available_parallelism().map_or(1, usize::from).min(count) {
            let (queue, sender) = (&queue, sender.clone());
            scope.spawn(move || {
                // The lock is released before the scenario runs.
                while let Some(s) = { queue.lock().unwrap_or_else(|e| e.into_inner()).pop_front() } {
                    let result = s.run(root, keep);
                    let _ = sender.send((s, result));
                }
            });
        }
        drop(sender);
        for (s, result) in results {
            let checks = result.unwrap_or_else(|e| vec![Check { good: false, text: e.to_string() }]);
            let good = checks.iter().all(|c| c.good);
            failed += usize::from(!good);
            println!("{} {:<16} {} ({} checks)", if good { "PASS" } else { "FAIL" }, s.id, s.name, checks.len());
            for c in checks.iter().filter(|c| verbose || !c.good) {
                println!("     {} {}", if c.good { "ok  " } else { "FAIL" }, c.text);
            }
        }
    });
    println!("{} of {count} scenarios pass", count - failed);
    Ok(failed == 0)
}
