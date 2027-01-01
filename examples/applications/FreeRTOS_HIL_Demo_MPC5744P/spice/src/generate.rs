//! Writes the netlists that follow from tables, so that the two cannot disagree.

use std::collections::{BTreeSet, HashMap, HashSet};
use std::fs;
use std::path::Path;

use regex::Regex;
use serde::Deserialize;

use crate::{Result, format_g};

/// Pads the board or the specification's harness uses, and pinmux.csv does not
/// have: the SPI of the PowerSBC, its LIN and its MUX_OUT, and the CTU trigger.
const EXTRA_PADS: [&str; 8] = ["PC4", "PC5", "PC6", "PC7", "PC14", "PD9", "PD12", "PB14"];
/// Translator channels whose MCU side is not on a header.
const TRANSLATED_PADS: [&str; 6] = ["PA13", "PG8", "PE15", "PG7", "PA10", "PA11"];
pub const ANALYZER: [&str; 8] = ["J1-5", "J1-7", "J1-9", "J1-11", "J1-13", "J1-15", "J5-15", "J3-14"];

#[derive(Debug, Clone, Deserialize)]
pub struct Pad {
    pub pad: String,
    pub header: String,
    pub function: String,
    pub direction: String,
}

/// A row of hardware/harness.csv.
#[derive(Debug, Clone, Deserialize)]
pub struct Wire {
    pub id: String,
    pub from: String,
    pub to: String,
    pub kind: String,
    pub purpose: String,
}

#[derive(Debug, Deserialize)]
struct HeaderPin {
    pin: String,
    net: String,
}

/// A part of a harness, as harness/spec.toml has them.
#[derive(Debug, Clone, Default, Deserialize)]
pub struct Component {
    #[serde(skip)]
    pub id: String,
    #[serde(rename = "type")]
    pub kind: String,
    pub terminals: Vec<String>,
    pub note: Option<String>,
    pub resistance_ohm: Option<f64>,
    pub capacitance_f: Option<f64>,
    pub model: Option<String>,
}

pub fn table<T: for<'a> Deserialize<'a>>(path: &Path) -> Result<Vec<T>> {
    let mut reader = csv::Reader::from_path(path).map_err(|e| format!("{}: {e}", path.display()))?;
    reader.deserialize().collect::<std::result::Result<_, _>>().map_err(|e| format!("{}: {e}", path.display()).into())
}

pub fn pinmux(root: &Path) -> Result<Vec<Pad>> {
    table(&root.join("../hardware/pinmux.csv"))
}

pub fn wires(root: &Path) -> Result<Vec<Wire>> {
    table(&root.join("../hardware/harness.csv"))
}

/// J1-5, DEVKIT.J1.05 and GND as SPICE nodes. Other names are nets of the harness.
pub fn node(name: &str) -> String {
    if name == "GND" {
        return "0".into();
    }
    let pin = name.strip_prefix("DEVKIT.").unwrap_or(name);
    if let Some((connector, number)) = pin.split_once(['-', '.'])
        && let Some(digits) = connector.strip_prefix('J')
        && let (Ok(_), Ok(number)) = (digits.parse::<u32>(), number.parse::<u32>())
    {
        return format!("j{digits}_{number}");
    }
    let plain = |c: char| if c.is_ascii_alphanumeric() { c.to_ascii_lowercase() } else { '_' };
    format!("n_{}", name.chars().map(plain).collect::<String>())
}

fn head(source: &str, text: &[&str]) -> Vec<String> {
    let mut out: Vec<String> = text.iter().map(|t| format!("* {t}")).collect();
    out.push(format!("* Written by 'devkit-spice generate' from {source}: change that"));
    out.push(String::new());
    out
}

fn board_net(net: &str) -> String {
    match net {
        "GND" => "0".into(),
        "LT_MCU-RSTx" => "lt_mcu_rstx".into(),
        "3V3_SR2" | "5V0_SR1" => format!("v{}", net.to_lowercase()),
        _ => net.to_lowercase(),
    }
}

fn pads_cir(root: &Path) -> Result<Vec<String>> {
    let rows = pinmux(root)?;
    let mut out = head("hardware/pinmux.csv", &[
        "Pads of the MPC5744P. g_<pad> and p_<pad> are what the MCU does (models/mcu.cir);",
        "q_<pad> is what it reads; cs_<pad> is the sampling capacitor of an ADC input",
    ]);
    // A pad has one row for each of its functions, and the last one counts.
    let mut names: Vec<&str> = Vec::new();
    for name in rows.iter().map(|r| r.pad.as_str()).chain(EXTRA_PADS) {
        if !names.contains(&name) {
            names.push(name);
        }
    }
    let used: HashMap<&str, &Pad> = rows.iter().map(|r| (r.pad.as_str(), r)).collect();
    for name in &names {
        let p = name.to_lowercase();
        let row = used.get(name);
        out.push(match row {
            Some(r) => format!("* {name}, {}: {}", r.header, r.function),
            None => format!("* {name}"),
        });
        out.push(format!("Vg_{p} g_{p} 0 DC 0"));
        out.push(format!("Vp_{p} p_{p} 0 DC 0"));
        out.push(format!("X_{p} {p} g_{p} p_{p} q_{p} vdd_hv_io PAD_IO"));
        if row.is_some_and(|r| r.direction == "analog") || *name == "PE7" {
            out.push(format!("Xadc_{p} {p} cs_{p} adc_smp ADC_IN"));
        }
    }
    out.extend(["", "* All ADC inputs sample while adc_smp is 1 V", "Vadc_smp adc_smp 0 DC 1", "",
        "* Pads on the headers that stay in their reset state"].map(String::from));
    let pad_name = Regex::new(r"^P[A-J]\d+$")?;
    let pins: Vec<HeaderPin> = table(&root.join("board/connectors.csv"))?;
    let idle: BTreeSet<(&str, u32)> = pins.iter().map(|p| p.net.as_str()).chain(TRANSLATED_PADS)
        .filter(|n| pad_name.is_match(n) && !names.contains(n))
        .map(|n| (&n[..2], n[2..].parse().unwrap_or(0)))
        .collect();
    out.extend(idle.iter().map(|(port, number)| {
        let p = format!("{}{number}", port.to_lowercase());
        format!("X_{p} {p} PAD_HIZ")
    }));
    Ok(out)
}

fn connectors_cir(root: &Path) -> Result<Vec<String>> {
    let mut out = head("board/connectors.csv", &[
        "Headers J1 to J6 of the DEVKIT-MPC5744P Rev. E1, SCH-29333 sheet 10:",
        "j<connector>_<pin> is the pin, behind 0.1 ohm of trace",
    ]);
    let mut floating = BTreeSet::new();
    for row in table::<HeaderPin>(&root.join("board/connectors.csv"))? {
        let pin = node(&row.pin);
        if row.net.is_empty() {
            out.push(format!("R_{pin} {pin} 0 1G"));
            continue;
        }
        let net = board_net(&row.net);
        out.push(format!("R_{pin} {pin} {net} 0.1"));
        if net.starts_with("cb_") || net.starts_with("ext_") {
            floating.insert(net);
        }
    }
    out.extend(["", "* Nets that the default jumpers leave open: J174 to J176, J178, J180, J31,",
        "* J39, and R81"].map(String::from));
    out.extend(floating.iter().map(|n| format!("R_{n} {n} 0 1G")));
    Ok(out)
}

/// The SPICE lines of a harness.
pub fn harness(components: &[Component], source: &str, text: &[&str]) -> Result<Vec<String>> {
    let mut text = text.to_vec();
    text.push("sw_<id> is a switch in that part: 1 V closed, 0 V open circuit");
    let mut out = head(source, &text);
    for c in components {
        let i = c.id.to_lowercase();
        let t: Vec<String> = c.terminals.iter().map(|x| node(x)).collect();
        out.push(format!("* {}: {}", c.id, c.note.clone().unwrap_or_else(|| c.terminals.join(" to "))));
        if matches!(c.kind.as_str(), "wire" | "resistor" | "capacitor" | "led") {
            out.push(format!("Vsw_{i} sw_{i} 0 DC 1"));
        }
        let missing = |what: &str| format!("{}: {what} missing", c.id);
        match (c.kind.as_str(), t.as_slice()) {
            ("wire" | "resistor", [a, b]) => {
                out.push(format!("X_{i} {a} {b} sw_{i} WIRE r={}", format_g(c.resistance_ohm.unwrap_or(0.05))));
            }
            ("capacitor", [a, b]) => {
                let value = c.capacitance_f.ok_or_else(|| missing("capacitance_f"))?;
                out.push(format!("S_{i} {a} {i}_m sw_{i} 0 SW_ON"));
                out.push(format!("C_{i} {i}_m {b} {}", format_g(value)));
                out.push(format!("R_{i} {i}_m {b} 1G"));
            }
            // Vi_<id> measures the current of the LED
            ("led", [a, b]) => {
                let model = c.model.as_ref().ok_or_else(|| missing("model"))?;
                out.push(format!("S_{i} {a} {i}_m sw_{i} 0 SW_ON"));
                out.push(format!("Vi_{i} {i}_m {i}_a 0"));
                out.push(format!("D_{i} {i}_a {b} {model}"));
            }
            // Supply from J5-10
            ("buffer", [a, b]) => out.push(format!("X_{i} {a} {b} j5_10 ref_buf BUF")),
            // 120 ohm on the module
            ("sn65hvd230", [txd, rxd, h, l, vcc]) => {
                out.push(format!("E_{i} ref_{i} 0 {vcc} 0 0.5"));
                out.push(format!("X_{i} {txd} {rxd} {h} {l} {vcc} {vcc} ref_{i} one CAN_XCVR ron=9 kbias=0.7"));
                out.push(format!("R_{i} {h} {l} 120"));
                out.push(format!("C_{i} {vcc} 0 0.1u"));
            }
            // USB-CAN interface of the PC, on can1
            ("can_station", [h, l]) => {
                out.extend(["Vsw_can1h sw_can1h 0 DC 1", "Vsw_can1l sw_can1l 0 DC 1", "Vsw_term1 sw_term1 0 DC 1"].map(String::from));
                out.push(format!("Xcable1 {h} {l} host1_h host1_l sw_can1h sw_can1l CAN_CABLE"));
                out.extend(["Sterm1 host1_h host1_t sw_term1 0 SW_ON", "Rterm1 host1_t host1_l 120",
                    "Vhost_can1 host_can1_txd 0 DC 3.3",
                    "Xhost1 host_can1_txd host_can1_rxd host1_h host1_l v5_host v3_host ref_host one CAN_XCVR ron=22",
                ].map(String::from));
            }
            (kind, _) => return Err(format!("{}: type '{kind}' with {} terminals", c.id, t.len()).into()),
        }
    }
    out.extend(["", "E_ref_buf ref_buf 0 j5_10 0 0.5", "",
        "* Logic analyzer: 1 Mohm and 10 pF on each channel, an estimate"].map(String::from));
    for (n, pin) in ANALYZER.iter().enumerate() {
        out.push(format!("R_la{n} {} 0 1Meg", node(pin)));
        out.push(format!("C_la{n} {} 0 10p", node(pin)));
    }
    Ok(out)
}

fn part(id: impl Into<String>, kind: &str, terminals: &[&str], note: &str) -> Component {
    Component {
        id: id.into(),
        kind: kind.into(),
        terminals: terminals.iter().map(|t| t.to_string()).collect(),
        note: (!note.is_empty()).then(|| note.to_string()),
        ..Component::default()
    }
}

/// The parts of hardware/harness.csv. Some of them exist only in its text.
pub fn from_wires(wires: &[Wire]) -> Result<Vec<Component>> {
    let pull_up = Regex::new(r"(\d+) kohm from (J\d+-\d+) to (J\d+-\d+)")?;
    let filter = Regex::new(r"^(\d+) kohm in series; (\d+) nF from (J\d+-\d+) to (J\d+-\d+)")?;
    let module = |t: &str| match t {
        "CAN-GND" => "GND".to_string(),
        _ => t.strip_prefix("CAN-").map_or(t.to_string(), |s| format!("CAN1_{s}")),
    };
    let (mut parts, mut can) = (Vec::new(), Vec::new());
    for w in wires {
        let (i, a, b) = (&w.id, w.from.as_str(), w.to.as_str());
        match w.kind.as_str() {
            "wire" | "ground" | "uart" => {
                parts.push(part(i, "wire", &[a, b], &w.purpose));
                if let Some(m) = pull_up.captures(&w.purpose) {
                    let resistance_ohm = Some(m[1].parse::<f64>()? * 1e3);
                    parts.push(Component { resistance_ohm, ..part(format!("{i}_PU"), "resistor", &[&m[2], &m[3]], "") });
                }
            }
            "rc" => {
                let m = filter.captures(&w.purpose).ok_or_else(|| format!("harness.csv: {i}: '{}'", w.purpose))?;
                let resistance_ohm = Some(m[1].parse::<f64>()? * 1e3);
                let capacitance_f = Some(m[2].parse::<f64>()? * 1e-9);
                parts.push(Component { resistance_ohm, ..part(format!("{i}_R"), "resistor", &[a, b], "") });
                parts.push(Component { capacitance_f, ..part(format!("{i}_C"), "capacitor", &[&m[3], &m[4]], "") });
            }
            "module" => can.push(part(i, "wire", &[&module(a), &module(b)], &w.purpose)),
            "led" => {
                let (drive, anode) = (format!("{b}.DRIVE"), format!("{b}.ANODE"));
                parts.push(part(format!("{i}_BUF"), "buffer", &[a, &drive], ""));
                parts.push(Component { resistance_ohm: Some(1e3), ..part(format!("{i}_R"), "resistor", &[&drive, &anode], "") });
                parts.push(Component { model: Some("LED_RED".into()), ..part(i, "led", &[&anode, "J2-13"], "") });
            }
            kind => return Err(format!("harness.csv: {i}: unknown kind {kind}").into()),
        }
    }
    parts.extend(can);
    parts.push(part("U_CAN1", "sn65hvd230", &["CAN1_TXD", "CAN1_RXD", "CAN1_H", "CAN1_L", "CAN1_VCC"],
        "SN65HVD230 module, with a termination of its own"));
    parts.push(part("HOST1", "can_station", &["CAN1_H", "CAN1_L"], "can1 of the PC: cable, termination, interface"));
    Ok(parts)
}

fn from_specification(root: &Path) -> Result<Vec<Component>> {
    let text = fs::read_to_string(root.join("harness/spec.toml"))?;
    let table: toml::Table = toml::from_str(&text)?;
    let components = table.get("component").and_then(|c| c.as_table()).ok_or("spec.toml: no component")?;
    let mut ids = HashSet::new();
    components.iter().map(|(id, value)| {
        if !ids.insert(id.to_lowercase()) {
            return Err(format!("spec.toml: {id} twice").into());
        }
        let c: Component = value.clone().try_into().map_err(|e| format!("spec.toml: {id}: {e}"))?;
        Ok(Component { id: id.clone(), ..c })
    }).collect()
}

/// Write the netlists, or with `check` only compare them. Returns the ones that were out of date.
pub fn run(root: &Path, check: bool) -> Result<Vec<&'static str>> {
    let outputs = [
        ("mcu/pads.cir", pads_cir(root)?),
        ("board/connectors.cir", connectors_cir(root)?),
        ("harness/hardware.cir", harness(&from_wires(&wires(root)?)?, "hardware/harness.csv",
            &["The harness that this firmware expects"])?),
        ("harness/spec.cir", harness(&from_specification(root)?, "harness/spec.toml",
            &["The harness of the specification, section 20. Not that of this firmware:", "see README.md"])?),
    ];
    let mut stale = Vec::new();
    for (name, lines) in outputs {
        let text = lines.join("\n") + "\n";
        if fs::read_to_string(root.join(name)).is_ok_and(|old| old == text) {
            continue;
        }
        if !check {
            fs::write(root.join(name), text)?;
        }
        stale.push(name);
    }
    Ok(stale)
}
