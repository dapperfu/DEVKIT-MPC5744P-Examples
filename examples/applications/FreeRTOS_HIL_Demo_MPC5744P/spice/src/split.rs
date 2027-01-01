//! Cuts a netlist at its supply rails into small circuits.
//!
//! The signals of the board meet only at the supplies, which large capacitors
//! hold. So each signal path can be solved alone: an edge then costs the time
//! steps of some dozens of nodes, and a path without edges costs nothing.

use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet};

use regex::Regex;

use crate::Result;

/// Nodes that the power circuit gives to all others. Header pins on one of them are rails too.
const RAILS: [&str; 15] = [
    "v3v3_sr1", "v3v3_sr2", "v5v0_sr1", "vdd_hv_io", "vdd_hv_adv", "vdd_aref", "vdd_lv", "ext_pwr", "v5_usb",
    "ref_io", "ref_33", "ref_buf", "inrst", "ninrst", "mcu_rstx",
];

/// A part of the circuit, as a netlist of its own.
pub struct Part {
    /// Needs a parameter `rail_<name>` for the voltage of each rail.
    pub netlist: String,
    /// The rails it uses. Each has the source `vrail_<name>` here, and in the
    /// power circuit the source `vload_<name>` for the current of all parts.
    /// The power circuit has all of them.
    pub rails: Vec<String>,
}

fn find(parent: &mut HashMap<String, String>, node: &str) -> String {
    let mut root = node.to_string();
    while let Some(next) = parent.get(&root).filter(|next| **next != root) {
        root = next.clone();
    }
    parent.insert(node.to_string(), root.clone());
    root
}

/// The nodes that a line connects to, in lower case.
fn terminals(line: &str, voltage: &Regex) -> Result<Vec<String>> {
    let lower = line.to_lowercase();
    let words: Vec<&str> = lower.split_whitespace().collect();
    let count = match lower.as_bytes()[0] {
        b'r' | b'c' | b'l' | b'd' | b'v' | b'i' => 2,
        b's' | b'e' | b'g' => 4,
        b'b' => 2,
        // The last word without '=' is the name of the subcircuit.
        b'x' => words.iter().filter(|w| !w.contains('=')).count().saturating_sub(2),
        _ => return Err(format!("cannot split the circuit at this line: {line}").into()),
    };
    let mut nodes: Vec<String> = words.iter().skip(1).take(count).map(|w| w.to_string()).collect();
    if nodes.len() != count {
        return Err(format!("too few nodes: {line}").into());
    }
    if lower.starts_with('b') {
        nodes.extend(voltage.captures_iter(&lower).flat_map(|c| [c.get(1), c.get(2)]).flatten().map(|m| m.as_str().to_string()));
    }
    Ok(nodes)
}

/// The global nodes that each subcircuit uses, also through those inside it.
fn hidden_nodes(common: &[String]) -> HashMap<String, BTreeSet<String>> {
    let lower: Vec<String> = common.iter().map(|l| l.to_lowercase()).collect();
    let globals: HashSet<&str> = lower.iter().filter(|l| l.starts_with(".global")).flat_map(|l| l.split_whitespace().skip(1)).collect();
    let mut bodies: HashMap<String, HashSet<&str>> = HashMap::new();
    let mut open: Vec<String> = Vec::new();
    for line in &lower {
        if line.starts_with(".subckt") {
            open.extend(line.split_whitespace().nth(1).map(String::from));
        } else if line.starts_with(".ends") {
            open.pop();
        } else if let Some(name) = open.last() {
            let words = line.split(|c: char| c.is_whitespace() || "(),".contains(c)).filter(|w| !w.is_empty());
            bodies.entry(name.clone()).or_default().extend(words);
        }
    }
    bodies.keys().map(|name| {
        let (mut seen, mut todo, mut nodes) = (HashSet::new(), vec![name.as_str()], BTreeSet::new());
        while let Some(next) = todo.pop() {
            if !seen.insert(next) {
                continue;
            }
            for word in bodies.get(next).into_iter().flatten() {
                if globals.contains(word) {
                    nodes.insert(word.to_string());
                }
                if bodies.contains_key(*word) {
                    todo.push(word);
                }
            }
        }
        (name.clone(), nodes)
    }).collect()
}

/// The rails of this circuit: those it has, and the header pins that a trace joins to one or to ground.
fn rails(devices: &[(String, bool, Vec<String>)]) -> Vec<String> {
    let present: HashSet<&str> = devices.iter().flat_map(|d| d.2.iter().map(String::as_str)).collect();
    let mut rails: Vec<String> = RAILS.iter().filter(|r| present.contains(*r)).map(|r| r.to_string()).collect();
    for (line, _, nodes) in devices {
        if line.to_lowercase().starts_with("r_j") && (nodes[1] == "0" || RAILS.contains(&nodes[1].as_str())) {
            rails.push(nodes[0].clone());
        }
    }
    rails
}

/// Split `netlist`. `power` tells which of its lines make the supplies; their part comes first.
pub fn split(netlist: &str, power: &HashSet<&str>) -> Result<Vec<Part>> {
    let voltage = Regex::new(r"v\(\s*([^\s,()]+)\s*(?:,\s*([^\s,()]+)\s*)?\)")?;

    // Join continued lines. Models, parameters and subcircuits go to every part.
    let mut lines: Vec<(String, bool)> = Vec::new();
    for line in netlist.lines().skip(1).filter(|l| !l.trim().is_empty() && !l.starts_with('*')) {
        match (line.strip_prefix('+'), lines.last_mut()) {
            (Some(more), Some((last, _))) => { last.push(' '); last.push_str(more); }
            _ => lines.push((line.trim().to_string(), power.contains(line))),
        }
    }
    let (mut common, mut nodesets, mut devices, mut depth) = (Vec::new(), Vec::new(), Vec::new(), 0);
    for (line, is_power) in lines {
        let lower = line.to_lowercase();
        depth += i32::from(lower.starts_with(".subckt"));
        if lower.starts_with(".nodeset") {
            nodesets.push(lower.clone());
        } else if depth > 0 || (lower.starts_with('.') && lower != ".end") {
            common.push(line);
        } else if lower != ".end" {
            let nodes = terminals(&line, &voltage)?;
            devices.push((line, is_power, nodes));
        }
        depth -= i32::from(lower.starts_with(".ends"));
    }

    let hidden = hidden_nodes(&common);
    for (line, _, nodes) in devices.iter_mut().filter(|d| d.0.starts_with(['x', 'X'])) {
        let lower = line.to_lowercase();
        let name = lower.split_whitespace().rfind(|w| !w.contains('='));
        nodes.extend(name.and_then(|n| hidden.get(n)).into_iter().flatten().cloned());
    }

    let rails = rails(&devices);

    // An ideal source to ground can be repeated in every part that uses its node.
    let is_source = |line: &str, nodes: &[String]| line.to_lowercase().starts_with('v') && nodes[1] == "0";
    let sources: BTreeMap<String, String> = devices.iter()
        .filter(|(line, is_power, nodes)| !is_power && is_source(line, nodes))
        .map(|(line, _, nodes)| (nodes[0].clone(), line.clone())).collect();
    if let Some(rail) = rails.iter().find(|r| sources.contains_key(*r)) {
        return Err(format!("a source outside of the power circuit drives the rail {rail}").into());
    }
    let one = devices.iter().find(|(line, _, nodes)| is_source(line, nodes) && nodes[0] == "one").map(|d| d.0.clone())
        .ok_or("the circuit has no node 'one'")?;
    let is_cut = |node: &str| node == "0" || node == "one" || rails.iter().any(|r| r == node) || sources.contains_key(node);

    // What shares any other node belongs together.
    const POWER: &str = " power";
    let mut parent = HashMap::new();
    for (_, is_power, nodes) in &devices {
        let mut inner = nodes.iter().filter(|n| !is_cut(n)).map(String::as_str).chain(is_power.then_some(POWER));
        let Some(first) = inner.next() else { continue };
        for other in inner {
            let (a, b) = (find(&mut parent, first), find(&mut parent, other));
            if a != b {
                parent.insert(a, b);
            }
        }
    }
    let mut groups: BTreeMap<usize, Vec<usize>> = BTreeMap::new();
    let mut numbers: HashMap<String, usize> = HashMap::from([(find(&mut parent, POWER), 0)]);
    for (n, (line, is_power, nodes)) in devices.iter().enumerate() {
        if !is_power && is_source(line, nodes) {
            continue;
        }
        // A part between two rails only is a load of the power circuit.
        let root = match nodes.iter().find(|n| !is_cut(n)) {
            Some(node) if !is_power => find(&mut parent, node),
            _ => find(&mut parent, POWER),
        };
        let next = numbers.len();
        groups.entry(*numbers.entry(root).or_insert(next)).or_default().push(n);
    }

    groups.into_iter().map(|(number, members)| {
        let used: BTreeSet<&str> = members.iter().flat_map(|&n| devices[n].2.iter().map(String::as_str)).collect();
        let mut out = vec![format!("* part {number}")];
        out.extend(common.iter().filter(|l| !l.to_lowercase().starts_with(".end") || l.to_lowercase().starts_with(".ends")).cloned());
        out.extend(members.iter().map(|&n| devices[n].0.clone()));
        out.extend(used.iter().filter_map(|n| sources.get(*n).cloned()));
        let mut own = rails.clone();
        if number == 0 {
            for rail in &rails {
                out.push(format!("Vload_{rail} load_{rail} 0 DC 0"));
                out.push(format!("Bload_{rail} {rail} 0 I=v(load_{rail})"));
            }
        } else {
            if used.contains("one") {
                out.push(one.clone());
            }
            own.retain(|r| used.contains(r.as_str()));
            out.extend(own.iter().map(|r| format!("Vrail_{r} {r} 0 DC {{rail_{r}}}")));
        }
        for set in &nodesets {
            let set: Vec<&str> = set.split_whitespace().skip(1)
                .filter(|s| voltage.captures(s).is_some_and(|c| used.contains(&c[1]))).collect();
            if number == 0 && !set.is_empty() {
                out.push(format!(".nodeset {}", set.join(" ")));
            }
        }
        out.push(".end".into());
        Ok(Part { netlist: out.join("\n") + "\n", rails: own })
    }).collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    const DECK: &str = "\
* two channels on one supply
.global one
.subckt PAD in out vdd
S1 vdd out in 0 SWT
R1 out one 1k
.ends
Vs src 0 DC 3.3
R_s src v3v3_sr2 0.02
Vone one 0 DC 1
Va a 0 DC 0
Vb b 0 DC 0
X_a a oa v3v3_sr2 PAD
X_b b ob v3v3_sr2 PAD
R_j1_1 j1_1 v3v3_sr2 0.1
R_a oa j1_1 1k
R_b ob
+ 0 1k
.model SWT SW(vt=0.5 vh=0.1 ron=1 roff=1e9)
.tran 1u 1 0 20u
.end
";

    fn parts(deck: &str) -> Vec<Part> {
        split(deck, &HashSet::from(["Vs src 0 DC 3.3", "R_s src v3v3_sr2 0.02", "Vone one 0 DC 1"])).unwrap()
    }

    fn has(part: &Part, name: &str) -> bool {
        part.netlist.lines().any(|l| l.split_whitespace().next() == Some(name))
    }

    #[test]
    fn channels_meet_only_at_rails() {
        let p = parts(DECK);
        assert_eq!(p.len(), 3);
        assert!(has(&p[0], "R_s") && has(&p[0], "R_j1_1") && has(&p[0], "Vload_v3v3_sr2"));
        assert!(has(&p[1], "X_a") && has(&p[1], "R_a") && has(&p[1], "Va") && !has(&p[1], "X_b"));
        assert!(has(&p[2], "X_b") && has(&p[2], "R_b") && !has(&p[2], "Va"));
        // A header pin on a supply is a rail; 'one' is used inside of the subcircuit only.
        assert_eq!(p[1].rails, ["v3v3_sr2", "j1_1"]);
        assert!(has(&p[1], "Vone"));
    }

    #[test]
    fn a_short_joins_channels() {
        let p = parts(&DECK.replace("\n.end\n", "\nRflt oa ob 1\n.end\n"));
        assert_eq!(p.len(), 2);
        assert!(has(&p[1], "X_a") && has(&p[1], "X_b") && has(&p[1], "Rflt"));
    }

    #[test]
    fn an_unknown_element_is_an_error() {
        assert!(split("t\nQ1 a b c M\n.end\n", &HashSet::new()).is_err());
    }
}
