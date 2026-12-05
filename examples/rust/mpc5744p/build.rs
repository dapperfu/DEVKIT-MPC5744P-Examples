//! Generates the register API from `MPC5744P.svd` with svd2rust.
//!
//! The SVD itself is generated from NXP's `MPC5744P.h` by
//! `rust/tools/header2svd.py`. With the `rt` feature, `device.x` (the default
//! INTC handlers) is put on the linker search path, where the linker script
//! of `mpc5744p-rt` includes it.

use std::env;
use std::fs;
use std::path::PathBuf;

use svd2rust::config::{Config, RustEdition, Target};

fn main() {
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let svd = fs::read_to_string("MPC5744P.svd").expect("read MPC5744P.svd");

    let mut config = Config::default();
    config.target = Target::None;
    config.edition = RustEdition::E2024;
    // The generated code is include!d into src/lib.rs, which carries the
    // crate attributes.
    config.make_mod = true;
    config.skip_crate_attributes = true;
    let generation = svd2rust::generate(&svd, &config).expect("svd2rust failed on MPC5744P.svd");
    fs::write(out.join("pac.rs"), generation.lib_rs).unwrap();

    if env::var_os("CARGO_FEATURE_RT").is_some() {
        fs::copy("device.x", out.join("device.x")).unwrap();
        println!("cargo:rustc-link-search={}", out.display());
    }
    println!("cargo:rerun-if-changed=MPC5744P.svd");
    println!("cargo:rerun-if-changed=device.x");
    println!("cargo:rerun-if-changed=build.rs");
}
