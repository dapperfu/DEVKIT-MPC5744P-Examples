//! The DEVKIT-MPC5744P and its HIL harness as a circuit, run by spice-rs.

mod board;
mod cosim;
mod generate;
mod measure;
mod parts;
mod scenario;
mod split;
mod stimulus;
mod xcp;

use std::path::{Path, PathBuf};
use std::process::ExitCode;

type Result<T> = std::result::Result<T, Box<dyn std::error::Error + Send + Sync>>;

const USAGE: &str = "\
devkit-spice: the DEVKIT-MPC5744P and its HIL harness as a circuit

  devkit-spice test [ID...] [-v] [--keep DIR]
      Run the scenarios of scenarios.toml, all or these. -v shows the checks
      that pass. --keep saves the netlist and the waveforms of each.
  devkit-spice list
      List the scenarios.
  devkit-spice cosim --elf FILE --a2l FILE [--select MASK] [--without ID]
                     [--fault 'SPICE line'] [--pot PART] [--quantum US]
                     [--csv FILE] [--read NAME]
                     [--write NAME=VALUE] [--whole]
      Close the loop: the firmware on e200-rs, the board and harness on
      spice-rs. MASK selects the board's own tests, bit n for test n of
      ../host/hil_tests.py. --without opens a part of ../hardware/harness.csv,
      --fault adds a line to the circuit, such as 'Rflt j5_1 0 1'. Both can be
      repeated. --pot turns the potentiometer, 0 to 1. --quantum is the time
      between two exchanges of signals. --csv saves the waveforms of the logic
      analyzer, the fault outputs and the ADC pads. --read prints a
      measurement or calibration of the A2L after the tests, --write sets a
      calibration before them. Both can be repeated.
      --whole solves the board as one circuit: much slower, to check the parts.
  devkit-spice generate [--check]
      Write the netlists that follow from tables, or tell whether they are
      out of date.

Exit status: 0 good, 1 a check failed, 2 an error.
";

/// A number as C's %g prints it.
fn format_g(x: f64) -> String {
    const DIGITS: i32 = 6;
    let scientific = format!("{x:.*e}", DIGITS as usize - 1);
    let (mantissa, exponent) = scientific.split_once('e').unwrap_or((&scientific, "0"));
    let exponent: i32 = exponent.parse().unwrap_or(0);
    let trim = |s: &str| if s.contains('.') { s.trim_end_matches('0').trim_end_matches('.').to_string() } else { s.to_string() };
    if (-4..DIGITS).contains(&exponent) {
        trim(&format!("{x:.*}", (DIGITS - 1 - exponent) as usize))
    } else {
        format!("{}e{}{:02}", trim(mantissa), if exponent < 0 { '-' } else { '+' }, exponent.abs())
    }
}

/// The options of a command: words, flags and `--name value` pairs.
struct Arguments {
    words: Vec<String>,
    flags: Vec<String>,
    values: Vec<(String, String)>,
}

impl Arguments {
    fn parse(arguments: &[String], flags: &[&str], values: &[&str]) -> Result<Self> {
        let mut out = Self { words: Vec::new(), flags: Vec::new(), values: Vec::new() };
        let mut rest = arguments.iter();
        while let Some(a) = rest.next() {
            if flags.contains(&a.as_str()) {
                out.flags.push(a.clone());
            } else if values.contains(&a.as_str()) {
                out.values.push((a.clone(), rest.next().ok_or_else(|| format!("{a} needs a value"))?.clone()));
            } else if a.starts_with('-') {
                return Err(format!("unknown option {a}\n\n{USAGE}").into());
            } else {
                out.words.push(a.clone());
            }
        }
        Ok(out)
    }

    fn has(&self, flag: &str) -> bool {
        self.flags.iter().any(|f| f == flag)
    }

    fn all(&self, name: &str) -> Vec<String> {
        self.values.iter().filter(|(n, _)| n == name).map(|(_, v)| v.clone()).collect()
    }

    fn last(&self, name: &str) -> Option<String> {
        self.all(name).pop()
    }

    fn need(&self, name: &str) -> Result<PathBuf> {
        Ok(self.last(name).ok_or_else(|| format!("{name} is required"))?.into())
    }
}

fn run() -> Result<bool> {
    // The tables and netlists are next to this source, wherever it is called from.
    let root = Path::new(env!("CARGO_MANIFEST_DIR"));
    let arguments: Vec<String> = std::env::args().skip(1).collect();
    let Some((command, rest)) = arguments.split_first() else {
        print!("{USAGE}");
        return Ok(true);
    };
    match command.as_str() {
        "test" => {
            let a = Arguments::parse(rest, &["-v"], &["--keep"])?;
            scenario::run(root, &a.words, a.has("-v"), a.last("--keep").map(PathBuf::from).as_deref())
        }
        "list" => scenario::list(root).map(|()| true),
        "generate" => {
            let check = Arguments::parse(rest, &["--check"], &[])?.has("--check");
            let stale = generate::run(root, check)?;
            for name in &stale {
                println!("{} {name}", if check { "out of date:" } else { "wrote" });
            }
            Ok(!check || stale.is_empty())
        }
        "cosim" => {
            let a = Arguments::parse(rest, &["--whole"], &["--elf", "--a2l", "--select", "--without", "--fault", "--pot", "--quantum", "--csv", "--read", "--write"])?;
            let select = match a.last("--select") {
                Some(text) => Some(match text.strip_prefix("0x") {
                    Some(hex) => u32::from_str_radix(hex, 16)?,
                    None => text.parse()?,
                }),
                None => None,
            };
            cosim::run(root, &cosim::Options {
                elf: a.need("--elf")?,
                a2l: a.need("--a2l")?,
                select,
                without: a.all("--without"),
                faults: a.all("--fault"),
                pot: a.last("--pot").map_or(Ok(0.5), |v| v.parse())?,
                quantum_us: a.last("--quantum").map_or(Ok(cosim::QUANTUM_US), |v| v.parse())?,
                csv: a.last("--csv").map(PathBuf::from),
                read: a.all("--read"),
                write: a.all("--write"),
                whole: a.has("--whole"),
            })
        }
        "-h" | "--help" | "help" => {
            print!("{USAGE}");
            Ok(true)
        }
        _ => Err(format!("unknown command {command}\n\n{USAGE}").into()),
    }
}

fn main() -> ExitCode {
    match run() {
        Ok(true) => ExitCode::SUCCESS,
        Ok(false) => ExitCode::from(1),
        Err(e) => {
            eprintln!("devkit-spice: {e}");
            ExitCode::from(2)
        }
    }
}

#[cfg(test)]
mod tests {
    use super::format_g;

    #[test]
    fn numbers_look_like_those_of_c() {
        for (x, text) in [(1000.0, "1000"), (0.05, "0.05"), (2.2e-7, "2.2e-07"), (47e3, "47000"), (1e6, "1e+06"),
            (0.0, "0"), (-1.0, "-1"), (123456.7, "123457"), (0.0001, "0.0001")] {
            assert_eq!(format_g(x), text);
        }
    }
}
