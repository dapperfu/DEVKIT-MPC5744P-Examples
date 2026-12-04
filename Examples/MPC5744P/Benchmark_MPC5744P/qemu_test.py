#!/usr/bin/env python3
"""Run Benchmark_MPC5744P in QEMU and check one run of its table.

Needs the e200 QEMU fork (github.com/dapperfu/qemu, branch
e200-vle-mpc5744p), which has the devkit-mpc5744p machine.

  ./qemu_test.py --qemu /path/to/qemu-system-ppc [--cpu CPU]
                 [Benchmark_MPC5744P.elf]

CPU is the core model: e200z4251n3 (the default, the MPC5744P core) for a
VLE=1 SPE=0 build, e200z446n3 or e200z760n3 for VLE=0 builds. The fork
decodes VLE code on the e200z4251n3 only, so it cannot run a VLE=1 SPE=1
build.

QEMU runs with -icount, so the guest's time is its instruction count
(8 ns per instruction) and the run is repeatable. The times are therefore
not those of the board: they show the instruction counts, not the cost of
an instruction.

Checks:
  - the header names the encoding and SPE setting
  - every operation of the table is there, with each of its implementations
  - the implementations of one operation give the same checksum
  - the fastest implementation of each operation took 0.5 to 1.5 times the
    target time
  - software float32_t arithmetic is slower than the instructions
Exit status 0 when every check passes.
"""
import argparse
import re
import subprocess
import sys

OPERATIONS = {
    "base_u32": ["native"], "base_u64": ["native"],
    "base_f32": ["hard", "soft"], "base_f64": ["soft"],
    "u32_add": ["native"], "u32_mul": ["native"], "u32_div": ["native"],
    "s32_div": ["native"], "u32_shift": ["native"], "u64_add": ["native"],
    "u64_mul": ["native"], "u64_div": ["soft"],
    "f32_add": ["hard", "soft"], "f32_sub": ["hard", "soft"],
    "f32_mul": ["hard", "soft"], "f32_div": ["hard", "soft"],
    "f32_cmp": ["hard", "soft"], "f32_from_s32": ["hard", "soft"],
    "f32_to_s32": ["hard", "soft"],
    "f64_add": ["soft"], "f64_mul": ["soft"], "f64_div": ["soft"],
}
SPE_OPERATIONS = {
    "base_spe": ["spe"],
    "u32_add": ["native", "spe"],
    "f32_add": ["hard", "soft", "spe"], "f32_sub": ["hard", "soft", "spe"],
    "f32_mul": ["hard", "soft", "spe"], "f32_div": ["hard", "soft", "spe"],
}
HEADER = re.compile(r"Benchmark_MPC5744P run 1: encoding=(\w+) spe=(\w+) "
                    r"opt=(\w+) target_ms=(\d+)")
ROW = re.compile(r"(\w+)\s+(native|hard|soft|spe)\s+(\d+)\s+(\d+)\s+(\d+)\s+"
                 r"(0x[0-9A-F]{8})$")


def run(qemu, cpu, elf, timeout):
    """The serial output up to the end of the first run."""
    proc = subprocess.Popen(
        [qemu, "-M", "devkit-mpc5744p", "-cpu", cpu, "-icount", "shift=3",
         "-display", "none", "-monitor", "none", "-serial", "stdio",
         "-kernel", elf],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    watchdog = subprocess.Popen(
        ["sh", "-c", "sleep %d; kill %d 2>/dev/null" % (timeout, proc.pid)])
    lines = []
    for line in proc.stdout:
        line = line.rstrip()
        print(line, flush=True)
        lines.append(line)
        if line.endswith("run 1 complete"):
            break
    proc.kill()
    watchdog.kill()
    return lines


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--qemu", default="qemu-system-ppc")
    parser.add_argument("--cpu", default="e200z4251n3")
    parser.add_argument("--timeout", type=int, default=900,
                        help="seconds to wait for the run (default 900)")
    parser.add_argument("elf", nargs="?", default="Benchmark_MPC5744P.elf")
    args = parser.parse_args()

    lines = run(args.qemu, args.cpu, args.elf, args.timeout)
    ok = True

    def check(name, cond):
        nonlocal ok
        ok = ok and bool(cond)
        print("%s: %s" % ("PASS" if cond else "FAIL", name), flush=True)

    header = next((m for m in map(HEADER.search, lines) if m), None)
    check("header line", header)
    check("run completed", lines and lines[-1].endswith("run 1 complete"))
    if not header:
        sys.exit(1)
    encoding, spe, _, target_ms = header.groups()
    check("encoding is VLE or BookE", encoding in ("VLE", "BookE"))

    rows = {}
    for match in filter(None, map(ROW.match, lines)):
        name, impl, _, time_us, ps, checksum = match.groups()
        rows.setdefault(name, {})[impl] = (int(time_us), int(ps), checksum)

    expected = dict(OPERATIONS)
    if spe == "on":
        expected.update(SPE_OPERATIONS)
    check("operations and implementations as expected",
          {k: sorted(v) for k, v in rows.items()} ==
          {k: sorted(v) for k, v in expected.items()})

    low, high = 500 * int(target_ms), 1500 * int(target_ms)
    for name, impls in rows.items():
        if len({c for _, _, c in impls.values()}) != 1:
            check("%s: one checksum" % name, False)
        fastest = min(t for t, _, _ in impls.values())
        if not low <= fastest <= high:
            check("%s: fastest takes %d us, in %d..%d" %
                  (name, fastest, low, high), False)
    check("checksums agree and fastest times are in range (see above)", ok)

    for name in ("f32_add", "f32_sub", "f32_mul", "f32_div"):
        impls = rows.get(name, {})
        check("%s: soft slower than hard" % name,
              "soft" in impls and "hard" in impls and
              impls["soft"][1] > impls["hard"][1])

    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
