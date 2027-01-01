//! A netlist, ready to run, with its signals by name.

use std::collections::HashMap;

use spice_rs::SimConfig;
use spice_rs::analysis::transient::Transient;
use spice_rs::parser::{Analysis, ParseResult, parse_netlist};
use spice_rs::runner::{apply_options, prepare};

use crate::Result;

const MAX_ITERATIONS: usize = 50;

pub struct Board {
    parsed: ParseResult,
    config: SimConfig,
    /// Equation of each node (`pd10`) and branch current (`vi_l0#branch`), lower case.
    equations: HashMap<String, usize>,
    /// Index of each device, lower case.
    devices: HashMap<String, usize>,
}

impl Board {
    /// `netlist` has a `.tran` line, whose stop time is the end of the run.
    pub fn new(netlist: &str) -> Result<Self> {
        let mut parsed = parse_netlist(netlist)?;
        let mut config = SimConfig::default();
        apply_options(&mut config, &parsed);
        prepare(&mut parsed, &config)?;
        let equations = parsed.circuit.nodes.iter().enumerate().map(|(i, n)| (n.name.to_lowercase(), i)).collect();
        let devices = parsed.circuit.devices.iter().enumerate().map(|(i, d)| (d.name().to_lowercase(), i)).collect();
        Ok(Self { parsed, config, equations, devices })
    }

    /// The equation of a node, or of the current through a voltage source when `name` ends in `#`.
    pub fn signal(&self, name: &str) -> Result<usize> {
        let key = if name.ends_with('#') { format!("{name}branch") } else { name.to_string() };
        self.equations.get(&key).copied().ok_or_else(|| format!("no node {name} in the circuit").into())
    }

    /// All equations by name; a branch current ends in `#branch`.
    pub fn signals(&self) -> &HashMap<String, usize> {
        &self.equations
    }

    pub fn devices(&self) -> &HashMap<String, usize> {
        &self.devices
    }

    pub fn source(&self, name: &str) -> Result<usize> {
        self.devices.get(name).copied().ok_or_else(|| format!("no source {name} in the circuit").into())
    }

    /// Find the operating point. Fails rather than start with a power-up.
    pub fn start(&mut self) -> Result<Transient<'_>> {
        let Analysis::Tran { step, stop, max_step, uic } = self.parsed.analysis else {
            return Err("the netlist has no .tran".into());
        };
        Ok(Transient::start(&mut self.parsed.circuit, &self.config, step, stop, max_step, MAX_ITERATIONS, uic,
            &self.parsed.ic_nodes)?)
    }
}
