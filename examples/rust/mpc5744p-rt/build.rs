//! Assembles the runtime's startup and vector code and installs the linker
//! script.
//!
//! rustc cannot assemble VLE (its LLVM has no e200 support), so the `.S`
//! files are assembled by the clang of the LLVM build with e200 and VLE
//! support that also links the programs: `powerpc-unknown-eabi-clang`, or
//! else `clang`, in `$LLVM_TOOLCHAIN_DIR/bin` or in `PATH`. The objects go
//! into a static library that the linker script pulls in with `EXTERN`.

use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

const SOURCES: &[&str] = &["asm/startup.S", "asm/vectors.S"];

/// The compiler under its target triplet name, and then as plain clang.
const CLANG_NAMES: &[&str] = &["powerpc-unknown-eabi-clang", "clang"];

/// The clang and the directory holding it and llvm-ar.
fn llvm_clang() -> (PathBuf, PathBuf) {
    let dirs: Vec<PathBuf> = match env::var_os("LLVM_TOOLCHAIN_DIR") {
        Some(dir) => vec![PathBuf::from(dir).join("bin")],
        None => env::split_paths(&env::var_os("PATH").unwrap_or_default()).collect(),
    };
    for name in CLANG_NAMES {
        for dir in &dirs {
            let clang = dir.join(name);
            if clang.is_file() {
                return (clang, dir.clone());
            }
        }
    }
    panic!("no powerpc-unknown-eabi-clang or clang found: set LLVM_TOOLCHAIN_DIR to an LLVM build with e200 and VLE support");
}

fn run(cmd: &mut Command) {
    let status = cmd.status().unwrap_or_else(|e| panic!("cannot run {cmd:?}: {e}"));
    assert!(status.success(), "{cmd:?} failed");
}

fn main() {
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let ram = env::var_os("CARGO_FEATURE_RAM").is_some();

    let script = if ram { "link-ram.x" } else { "link.x" };
    fs::copy(script, out.join("link.x")).unwrap();
    fs::copy("exceptions.x", out.join("exceptions.x")).unwrap();
    println!("cargo:rustc-link-search={}", out.display());

    // Only the e200 target needs (and can link) the assembly; a host build
    // (cargo doc, cargo test of a dependent) skips it.
    if env::var("CARGO_CFG_TARGET_ARCH").as_deref() == Ok("powerpc") {
        let (clang, bin) = llvm_clang();
        let mut objects = Vec::new();
        for src in SOURCES {
            let obj = out.join(Path::new(src).with_extension("o").file_name().unwrap());
            let mut cmd = Command::new(&clang);
            cmd.args(["--target=powerpc-unknown-eabi", "-mcpu=e200z4251n3", "-mvle", "-mregnames", "-g", "-c"]);
            if !ram {
                cmd.arg("-DSTART_FROM_FLASH");
            }
            cmd.arg(src).arg("-o").arg(&obj);
            run(&mut cmd);
            objects.push(obj);
        }
        let lib = out.join("libmpc5744p_rt_asm.a");
        let _ = fs::remove_file(&lib);
        run(Command::new(bin.join("llvm-ar")).arg("crs").arg(&lib).args(&objects));
        println!("cargo:rustc-link-lib=static=mpc5744p_rt_asm");
    }

    for f in SOURCES.iter().chain(&["link.x", "link-ram.x", "exceptions.x", "build.rs"]) {
        println!("cargo:rerun-if-changed={f}");
    }
    println!("cargo:rerun-if-env-changed=LLVM_TOOLCHAIN_DIR");
}
