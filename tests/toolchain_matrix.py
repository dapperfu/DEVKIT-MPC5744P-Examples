#!/usr/bin/env python3
"""Build the MPC5744P C examples with every mix of GNU and LLVM tools.

The four stages of a build, each done by either toolchain:

  compile   gnu:  NXP powerpc-eabivle-gcc -S (and -E for .S files)
            llvm: clang -S (and -E for .S files)
  assemble  gnu:  GNU as of the NXP binutils, run through gcc -c -x assembler
            llvm: the clang integrated assembler, clang -c -x assembler
  link      gnu:  GNU ld through gcc, with the EWL specs file and libgcc,
                  as make/include.mk links for TOOLCHAIN=gcc
            llvm: ld.lld through clang, with the EWL libraries and
                  compiler-rt, as make/include.mk links for TOOLCHAIN=llvm
  convert   gnu:  powerpc-eabivle-objcopy
            llvm: llvm-objcopy
            each to Intel HEX, S-records and raw binary, with --strip-all

Every compiler's output goes to both assemblers, every assembler's objects
to both linkers, and every ELF through both objcopy tools: 8 mixes, of which
the 2 valid ones are built (see below), 2 ELF files and 12 images per example. The compiler and linker flags are the ones make/include.mk
gives the example for TOOLCHAIN=gcc and TOOLCHAIN=llvm, read from make.

Two adjustments make the mixes fair, each what a mixed build needs anyway:

  - clang writes its assembly with -fno-integrated-as -gdwarf-4, as it does
    when it hands its output to an external assembler: binutils 2.28 reads
    neither the .addrsig directives nor the DWARF 5 .file entries of clang's
    integrated mode. Both assemblers get that same file, so the two
    assemblers of one compiler read identical input.
  - GCC's code calls __eabi from main (EABI start-up), which only libgcc
    has. An ld.lld link of GCC's objects adds GCC's libgcc.a after
    compiler-rt, so compiler-rt still provides what both have.

Each ELF passes when:
  - both objcopy tools convert it, and their outputs decode to one memory
    image: both .hex, both .s19 and both .bin hold the same bytes at the
    same addresses, every record checksum is right, and each .bin is that
    image from its lowest address with gaps filled with zeros
  - the start address in the .hex and .s19 is the ELF entry point
  - every executable section is marked VLE (SHF_PPC_VLE), so the core can
    run it, and the entry point lies in one
  - for a flash build, the image holds the boot header: RCHW 0x015A0000 at
    0x00FA0000 and the entry point (_start) as reset vector at 0x00FA0004

Only the two pure mixes are valid and built: gcc + GNU as + GNU ld and
clang + LLVM as + ld.lld. The other six, which hand one toolchain's output to
the other's assembler or linker, are invalid (INVALID_MIXES) and not built.
The supported builds are the two pure toolchains, GNU and LLVM, and the more
the LLVM toolchain is fixed the further the two move apart: the LLVM
assembler rejects some of the VLE instructions GCC 4.9 writes, ld.lld puts
GCC's .jcr section at a RAM address in the flash image, and llvm-objcopy
rejects some ELF files GNU ld links from clang's objects. The table shows
the six as "invalid", and they do not count as failures. Both objcopy tools
still convert each ELF, and their outputs are compared.

The report also says which mixes give byte-identical images, for example
whether the GNU and the LLVM assembler encoded one compiler's output to the
same machine code. Those comparisons are information, not checks.

Nothing is written to the examples: all output goes to --out (default
build/toolchain-matrix, ignored by git), with a log of every command of a
stage next to its output. Exit status 0 when every stage and check passes,
1 when one fails, 2 when the toolchains cannot be found.

Usage:
  LLVM_TOOLCHAIN_DIR=/path/to/llvm tests/toolchain_matrix.py [options]

  -e, --example NAME   only this example (repeatable; default: all)
  --ram                RAM build (RAM=1), which has no boot header
  -j, --jobs N         examples built at once (default: CPU count)
  -o, --out DIR        output directory
  -v, --verbose        print the full output of each failed command
"""

import argparse
import concurrent.futures
import itertools
import os
import re
import shlex
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
# examples/<category>/<example>
EXAMPLES_DIR = REPO / "examples"
# Examples that are not part of the matrix. The two benchmarks build with
# both toolchains (make toolchains in their directories), but their Makefiles
# compile one source twice, with -mhard-float and with -msoft-float, which
# the per-source stages of the matrix do not do. Benchmark_EWL_MPC5744P also
# links each of the two objects with an EWL library before the program's link.
NOT_IN_MATRIX = {"Benchmark_MPC5744P", "Benchmark_EWL_MPC5744P"}

TOOLS = ("gnu", "llvm")
# (compiler, assembler, linker) mixes that are not built: every mix of the
# two toolchains. Only the pure GNU and the pure LLVM build are valid (see
# the module docstring).
INVALID_MIXES = {key for key in itertools.product(TOOLS, repeat=3)
                 if len(set(key)) > 1}
TOOLCHAIN = {"gnu": "gcc", "llvm": "llvm"}  # make/include.mk's TOOLCHAIN values
COMPILER_NAME = {"gnu": "gcc", "llvm": "clang"}
ASSEMBLER_NAME = {"gnu": "GNU as", "llvm": "LLVM as"}
LINKER_NAME = {"gnu": "GNU ld", "llvm": "ld.lld"}
OBJCOPY_NAME = {"gnu": "GNU objcopy", "llvm": "llvm-objcopy"}
FORMATS = {"hex": "ihex", "s19": "srec", "bin": "binary"}

# clang's assembly for an external assembler (see the module docstring)
CLANG_EXTERNAL_AS_FLAGS = ["-fno-integrated-as", "-gdwarf-4"]

RCHW_ADDRESS = 0x00FA0000
RCHW_VALUE = 0x015A0000  # VLE_ENABLE | MPC57xx_ID (flashrchw.c)
RESET_VECTOR_ADDRESS = 0x00FA0004
RAM_START = 0x40000000  # SRAM starts here; the flash lies below

# A .bin larger than this is compared by size only (it is mostly gap)
MAX_BINARY = 64 << 20

SHF_ALLOC = 0x2
SHF_EXECINSTR = 0x4
SHF_PPC_VLE = 0x10000000

# What make/include.mk computes for an example, printed by make
MAKE_VARS = (
    "C_FLAGS", "LD_FLAGS", "LD_LIBS", "SRC_C", "SRC_S", "MACH_FLAGS",
    "TOOLCHAIN_FLAGS", "CC", "OBJCOPY", "BIN_ROOT", "VLE_TOOLCHAIN_DIR",
)
PRINT_RULE = (
    "__toolchain_matrix_vars:\n"
    "\t@:$(foreach v,%s,$(info $(v)=$(strip $($(v)))))\n" % " ".join(MAKE_VARS)
)


class SetupError(Exception):
    """The toolchains or the build configuration cannot be used."""


class StageError(Exception):
    """A command of a build stage failed."""

    def __init__(self, stage, cmd, cwd, output):
        super().__init__(stage)
        self.stage = stage
        self.cmd = cmd
        self.cwd = cwd
        self.output = output


class Toolchain:
    """make/include.mk's settings of one example for one TOOLCHAIN."""

    def __init__(self, example, toolchain, ram):
        cmd = ["make", "-s", "--no-print-directory", "-C", str(example),
               "-f", "Makefile", "-f", "-", "TOOLCHAIN=" + toolchain]
        if ram:
            cmd.append("RAM=1")
        cmd.append("__toolchain_matrix_vars")
        result = subprocess.run(cmd, input=PRINT_RULE, text=True,
                                capture_output=True)
        if result.returncode != 0:
            raise SetupError("make TOOLCHAIN=%s in %s failed:\n%s" % (
                toolchain, example, result.stderr.strip()))
        values = {}
        for line in result.stdout.splitlines():
            name, sep, value = line.partition("=")
            if sep and name in MAKE_VARS:
                values[name] = value
        missing = [v for v in MAKE_VARS if v not in values]
        if missing:
            raise SetupError("make did not print %s for %s" % (missing, example))

        # The EWL libraries the link names. make builds them from the
        # e200_ewl2 submodule unless VLE_EWL_DIR names a built EWL.
        result = subprocess.run(
            ["make", "-s", "--no-print-directory", "-C", str(example),
             "TOOLCHAIN=" + toolchain, "ewl"], text=True, capture_output=True)
        if result.returncode != 0:
            raise SetupError("make TOOLCHAIN=%s ewl in %s failed:\n%s" % (
                toolchain, example, result.stderr.strip()))

        self.toolchain = toolchain
        self.c_flags = shlex.split(values["C_FLAGS"])
        self.ld_flags = shlex.split(values["LD_FLAGS"])
        self.ld_libs = shlex.split(values["LD_LIBS"])
        self.mach_flags = shlex.split(values["MACH_FLAGS"])
        self.toolchain_flags = shlex.split(values["TOOLCHAIN_FLAGS"])
        self.sources = shlex.split(values["SRC_C"]) + shlex.split(values["SRC_S"])
        self.cc = values["CC"]
        self.objcopy = values["OBJCOPY"]
        self.bin_root = values["BIN_ROOT"]
        self.env = dict(os.environ)
        self.runtime = None
        if toolchain == "gcc":
            # make/include.mk's CC_ENV: GCC finds cc1, as and ld through PATH
            vle = values["VLE_TOOLCHAIN_DIR"]
            self.env["PATH"] = "%s/powerpc-eabivle/bin:%s/bin:%s" % (
                vle, vle, self.env.get("PATH", ""))
            self.runtime = self.gcc_runtime()

        stems = [Path(s).stem for s in self.sources]
        if len(set(stems)) != len(stems):
            raise SetupError("%s has two sources with one name: %s" % (
                example, " ".join(self.sources)))

    def gcc_runtime(self):
        """What the gcc driver links around the objects: its start files
        before them (ecrti.o, crtbegin.o), libgcc, and its end files after
        them (crtend.o, ecrtn.o), as (start files, libgcc, end files)."""
        with tempfile.TemporaryDirectory() as tmp:
            # gcc wants its inputs to exist, even for -###
            marker = str(Path(tmp) / "toolchain_matrix_marker.o")
            Path(marker).touch()
            result = subprocess.run(
                [self.cc] + self.ld_flags + [marker, "-###", "-o", "/dev/null"],
                cwd=tmp, env=self.env, text=True, capture_output=True)
        links = [line for line in result.stderr.splitlines()
                 if "collect2" in line and marker in line]
        if result.returncode != 0 or not links:
            raise SetupError("%s -### shows no link command:\n%s" % (
                self.cc, result.stderr.strip()))
        args = shlex.split(links[-1])
        position = args.index(marker)
        start = [a for a in args[:position] if a.endswith(".o")]
        end = [a for a in args[position + 1:] if a.endswith(".o")]
        result = subprocess.run(
            [self.cc] + self.toolchain_flags + self.mach_flags +
            ["-print-libgcc-file-name"], env=self.env, text=True,
            capture_output=True)
        libgcc = result.stdout.strip()
        for path in start + end + [libgcc]:
            if not Path(path).is_file():
                raise SetupError("GCC runtime file %s not found" % path)
        return start, libgcc, end


def run(stage, cmd, cwd, env, log):
    """Runs one command of a stage; its output goes to the log file."""
    result = subprocess.run(cmd, cwd=cwd, env=env, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    with open(log, "a") as f:
        f.write("$ (cd %s && %s)\n%s" % (cwd, shlex.join(cmd), result.stdout))
    if result.returncode != 0:
        raise StageError(stage, cmd, cwd, result.stdout)


def compile_sources(tc, out):
    """Compiles C to assembly and preprocesses .S files: one .s per source."""
    out.mkdir(parents=True, exist_ok=True)
    log = out / "compile.log"
    log.write_text("")
    extra = CLANG_EXTERNAL_AS_FLAGS if tc.toolchain == "llvm" else []
    files = []
    for src in tc.sources:
        asm = out / (Path(src).stem + ".s")
        mode = "-S" if src.endswith(".c") else "-E"
        run("compile", [tc.cc] + tc.c_flags + extra + [mode, src, "-o", str(asm)],
            out, tc.env, log)
        files.append(asm)
    return files


def assemble(tc, asm_files, out):
    """Assembles every .s file with the assembler of this toolchain."""
    out.mkdir(parents=True, exist_ok=True)
    log = out / "assemble.log"
    log.write_text("")
    quiet = ["-Wno-unused-command-line-argument"] if tc.toolchain == "llvm" else []
    objects = []
    for asm in asm_files:
        obj = out / (asm.stem + ".o")
        run("assemble", [tc.cc] + tc.toolchain_flags + tc.mach_flags + quiet +
            ["-c", "-x", "assembler", str(asm), "-o", str(obj)], out, tc.env, log)
        objects.append(obj)
    return objects


def link(tc, objects, out, compiler_tc):
    """Links as make/include.mk does for this toolchain; the map lands in out."""
    out.mkdir(parents=True, exist_ok=True)
    log = out / "link.log"
    log.write_text("")
    start, libs, end = [], list(tc.ld_libs), []
    if tc.toolchain == "llvm" and compiler_tc.runtime:
        # GCC's objects with GCC's runtime, as the gcc driver links them;
        # compiler-rt stays ahead of libgcc
        start, libgcc, end = compiler_tc.runtime
        group_end = (libs.index("-Wl,--end-group") if "-Wl,--end-group" in libs
                     else len(libs))
        libs.insert(group_end, libgcc)
    elf = out / (tc.bin_root + ".elf")
    run("link", [tc.cc] + tc.ld_flags + start + [str(o) for o in objects] +
        libs + end + ["-o", str(elf)], out, tc.env, log)
    return elf


def convert(tc, elf, tool):
    """Converts the ELF to the three image formats with one objcopy."""
    log = elf.parent / ("convert-%s.log" % tool)
    log.write_text("")
    images = {}
    for ext, fmt in FORMATS.items():
        image = elf.with_name("%s.%s.%s" % (elf.stem, tool, ext))
        image.unlink(missing_ok=True)
        run("convert", [tc.objcopy, "--strip-all", "--output-target", fmt,
                        str(elf), str(image)], elf.parent, tc.env, log)
        images[ext] = image
    return images


########################################################################
# Image and ELF checks
########################################################################

class Image:
    """A memory image: sorted, merged (address, bytes) segments."""

    def __init__(self):
        self.records = []
        self.start = None

    def add(self, address, data):
        if data:
            self.records.append((address, bytes(data)))

    def segments(self):
        merged = []
        for address, data in sorted(self.records):
            if merged and address < merged[-1][0] + len(merged[-1][1]):
                raise ValueError("overlapping data at 0x%08X" % address)
            if merged and address == merged[-1][0] + len(merged[-1][1]):
                merged[-1][1].extend(data)
            else:
                merged.append((address, bytearray(data)))
        return [(a, bytes(d)) for a, d in merged]


def read_ihex(path):
    image = Image()
    base = 0
    for number, line in enumerate(path.read_text().splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        if not line.startswith(":"):
            raise ValueError("%s:%d: not an Intel HEX record" % (path.name, number))
        record = bytes.fromhex(line[1:])
        if len(record) < 5 or len(record) != record[0] + 5:
            raise ValueError("%s:%d: wrong record length" % (path.name, number))
        if sum(record) & 0xFF:
            raise ValueError("%s:%d: wrong checksum" % (path.name, number))
        count, offset, kind = record[0], (record[1] << 8) | record[2], record[3]
        data = record[4:4 + count]
        if kind == 0x00:
            image.add(base + offset, data)
        elif kind == 0x01:
            break
        elif kind == 0x02:
            base = int.from_bytes(data, "big") << 4
        elif kind == 0x04:
            base = int.from_bytes(data, "big") << 16
        elif kind == 0x03:
            image.start = (int.from_bytes(data[:2], "big") << 4) + \
                int.from_bytes(data[2:], "big")
        elif kind == 0x05:
            image.start = int.from_bytes(data, "big")
        else:
            raise ValueError("%s:%d: record type %02X" % (path.name, number, kind))
    return image


SREC_ADDRESS_BYTES = {"0": 2, "1": 2, "2": 3, "3": 4, "5": 2, "6": 3,
                      "7": 4, "8": 3, "9": 2}


def read_srec(path):
    image = Image()
    for number, line in enumerate(path.read_text().splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        if len(line) < 4 or line[0] != "S" or line[1] not in SREC_ADDRESS_BYTES:
            raise ValueError("%s:%d: not an S-record" % (path.name, number))
        record = bytes.fromhex(line[2:])
        if len(record) != record[0] + 1:
            raise ValueError("%s:%d: wrong record length" % (path.name, number))
        if (sum(record) & 0xFF) != 0xFF:
            raise ValueError("%s:%d: wrong checksum" % (path.name, number))
        width = SREC_ADDRESS_BYTES[line[1]]
        address = int.from_bytes(record[1:1 + width], "big")
        data = record[1 + width:-1]
        if line[1] in "123":
            image.add(address, data)
        elif line[1] in "789":
            image.start = address
    return image


def flatten(segments):
    """What objcopy -O binary writes: lowest to highest address, zero gaps."""
    if not segments:
        return b""
    base = segments[0][0]
    end = segments[-1][0] + len(segments[-1][1])
    data = bytearray(end - base)
    for address, chunk in segments:
        data[address - base:address - base + len(chunk)] = chunk
    return bytes(data)


def word_at(segments, address):
    for base, chunk in segments:
        if base <= address and address + 4 <= base + len(chunk):
            return int.from_bytes(chunk[address - base:address - base + 4], "big")
    return None


def elf_info(path):
    """Entry point and allocated sections of a 32-bit big-endian ELF."""
    data = path.read_bytes()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 2:
        raise ValueError("%s is not a 32-bit big-endian ELF" % path.name)
    entry, = struct.unpack_from(">I", data, 24)
    shoff, = struct.unpack_from(">I", data, 32)
    shentsize, shnum, shstrndx = struct.unpack_from(">HHH", data, 46)
    headers = [struct.unpack_from(">10I", data, shoff + i * shentsize)
               for i in range(shnum)]
    strtab = headers[shstrndx][4]

    def name(offset):
        end = data.index(b"\0", strtab + offset)
        return data[strtab + offset:end].decode()

    sections = [(name(h[0]), h[2], h[3], h[5]) for h in headers
                if h[2] & SHF_ALLOC]
    return entry, sections


def check_elf(elf, images, ram):
    """Checks one ELF and the images of the objcopy tools that converted it.

    Returns the problems found and the decoded image as segments (None if no
    image could be decoded)."""
    problems = []
    entry, sections = elf_info(elf)

    for name, flags, address, size in sections:
        if flags & SHF_EXECINSTR and size and not flags & SHF_PPC_VLE:
            problems.append("section %s is executable but not marked VLE" % name)
    if not any(flags & SHF_EXECINSTR and flags & SHF_PPC_VLE and
               address <= entry < address + size
               for _, flags, address, size in sections):
        problems.append("entry point 0x%08X is not in a VLE section" % entry)

    decoded = {}
    for tool, files in images.items():
        for ext, reader in (("s19", read_srec), ("hex", read_ihex)):
            try:
                image = reader(files[ext])
                decoded[(tool, ext)] = image.segments()
            except ValueError as error:
                problems.append("%s: %s" % (OBJCOPY_NAME[tool], error))
                continue
            if image.start != entry:
                problems.append("%s .%s start address %s, not the entry point" % (
                    OBJCOPY_NAME[tool], ext,
                    "missing" if image.start is None else "0x%08X" % image.start))
    if not decoded:
        return problems, None

    reference_key = next(iter(decoded))
    reference = decoded[reference_key]
    for key, segments in decoded.items():
        if segments != reference:
            problems.append("%s .%s and %s .%s hold different data" % (
                OBJCOPY_NAME[key[0]], key[1],
                OBJCOPY_NAME[reference_key[0]], reference_key[1]))

    if reference:
        low = reference[0][0]
        high = reference[-1][0] + len(reference[-1][1])
    else:
        low = high = 0
    if high - low <= MAX_BINARY:
        binary = flatten(reference)
        for tool, files in images.items():
            if files["bin"].read_bytes() != binary:
                problems.append("%s .bin is not the image of the .hex and .s19" %
                                OBJCOPY_NAME[tool])
    else:
        # A .bin this large is mostly gap: compare only its size
        for tool, files in images.items():
            size = files["bin"].stat().st_size
            if size != high - low:
                problems.append(
                    "%s .bin is %d bytes, not the %d bytes from 0x%08X to "
                    "0x%08X of the .hex and .s19" % (
                        OBJCOPY_NAME[tool], size, high - low, low, high))

    if not ram:
        # Flash programming writes flash only: data at RAM addresses is lost
        for address, chunk in reference:
            if address + len(chunk) > RAM_START:
                address = max(address, RAM_START)
                names = [name for name, _, start, size in sections
                         if start <= address < start + size]
                problems.append(
                    "flash image holds data at RAM address 0x%08X%s, which "
                    "flash programming cannot load" % (
                        address, " (%s)" % ", ".join(names) if names else ""))
        rchw = word_at(reference, RCHW_ADDRESS)
        vector = word_at(reference, RESET_VECTOR_ADDRESS)
        if rchw != RCHW_VALUE:
            problems.append("RCHW at 0x%08X is %s, not 0x%08X" % (
                RCHW_ADDRESS, "missing" if rchw is None else "0x%08X" % rchw,
                RCHW_VALUE))
        if vector != entry:
            problems.append("reset vector at 0x%08X is %s, not the entry point" % (
                RESET_VECTOR_ADDRESS,
                "missing" if vector is None else "0x%08X" % vector))
    return problems, reference


########################################################################
# The matrix of one example
########################################################################

class Combo:
    """One compiler + assembler + linker mix of one example."""

    def __init__(self, cc, asm, ld):
        self.cc, self.asm, self.ld = cc, asm, ld
        self.failure = None   # StageError of compile, assemble or link
        self.convert_failures = {}  # objcopy tool -> StageError
        self.problems = []    # failed checks
        self.image = None     # decoded image (segments)

    @property
    def key(self):
        return (self.cc, self.asm, self.ld)

    @property
    def invalid(self):
        return self.key in INVALID_MIXES

    @property
    def directory(self):
        return "cc-%s.as-%s.ld-%s" % self.key

    @property
    def label(self):
        return "%s + %s + %s" % (COMPILER_NAME[self.cc], ASSEMBLER_NAME[self.asm],
                                 LINKER_NAME[self.ld])

    @property
    def built(self):
        return self.failure is None

    @property
    def ok(self):
        return self.built and not self.convert_failures and not self.problems


def build_example(example, out, ram):
    toolchains = {tool: Toolchain(example, TOOLCHAIN[tool], ram) for tool in TOOLS}
    combos = [Combo(*key) for key in itertools.product(TOOLS, TOOLS, TOOLS)]
    asm_files, objects = {}, {}
    failures = {}  # (cc,) or (cc, asm) -> StageError, shared by what it blocks

    for cc in TOOLS:
        try:
            asm_files[cc] = compile_sources(toolchains[cc], out / ("cc-" + cc))
        except StageError as error:
            failures[(cc,)] = error
    needed = {(c.cc, c.asm) for c in combos if not c.invalid}
    for cc, asm in itertools.product(TOOLS, TOOLS):
        if (cc, asm) not in needed:
            continue
        if (cc,) in failures:
            failures[(cc, asm)] = failures[(cc,)]
            continue
        try:
            objects[(cc, asm)] = assemble(toolchains[asm], asm_files[cc],
                                          out / ("cc-%s.as-%s" % (cc, asm)))
        except StageError as error:
            failures[(cc, asm)] = error

    for combo in combos:
        if combo.invalid:
            continue
        if (combo.cc, combo.asm) in failures:
            combo.failure = failures[(combo.cc, combo.asm)]
            continue
        try:
            elf = link(toolchains[combo.ld], objects[(combo.cc, combo.asm)],
                       out / combo.directory, toolchains[combo.cc])
        except StageError as error:
            combo.failure = error
            continue
        images = {}
        for tool in TOOLS:
            try:
                images[tool] = convert(toolchains[tool], elf, tool)
            except StageError as error:
                combo.convert_failures[tool] = error
        try:
            combo.problems, combo.image = check_elf(elf, images, ram)
        except ValueError as error:
            combo.problems = [str(error)]
    return combos


########################################################################
# Report
########################################################################

ERROR_RE = re.compile(r"(?:^|\s)(?:[Ee]rror|ERROR):\s*(.*)")


def error_messages(output):
    """The error messages of a failed command, each with the source text a
    clang diagnostic quotes under it."""
    lines = output.splitlines()
    messages = []
    for i, line in enumerate(lines):
        match = ERROR_RE.search(line)
        if not match:
            continue
        message = match.group(1).strip()
        if message.startswith("linker command failed"):
            continue
        if i + 2 < len(lines) and lines[i + 2].strip().startswith("^"):
            message += ": " + " ".join(lines[i + 1].split())
        messages.append(message)
    if not messages:
        rest = [l.strip() for l in lines if l.strip()]
        messages.append(rest[0] if rest else "exit status not 0")
    return messages


def summarize(messages, limit=6):
    """Distinct messages with how often each occurs; instructions grouped by
    mnemonic."""
    counts, examples = {}, {}
    for message in messages:
        head, sep, source = message.partition(": ")
        key = message
        if sep and source and not source.startswith("0x"):
            key = head + ": " + source.split()[0]
        counts[key] = counts.get(key, 0) + 1
        examples.setdefault(key, message)
    lines = ["%s%s" % (examples[k], " (%d times)" % counts[k] if counts[k] > 1 else "")
             for k in sorted(counts, key=lambda k: -counts[k])]
    if len(lines) > limit:
        lines = lines[:limit] + ["... %d more" % (len(lines) - limit)]
    return lines


def relative(path):
    try:
        return str(Path(path).relative_to(Path.cwd()))
    except ValueError:
        return str(path)


def compare(combos, vary):
    """Pairs of combos that differ only in one stage: (same, different)."""
    by_key = {c.key: c for c in combos}
    index = {"cc": 0, "asm": 1, "ld": 2}[vary]
    same, different = [], []
    for combo in combos:
        if combo.key[index] != "gnu" or combo.image is None:
            continue
        other_key = list(combo.key)
        other_key[index] = "llvm"
        other = by_key[tuple(other_key)]
        if other.image is None:
            continue
        (same if combo.image == other.image else different).append(combo)
    return same, different


def report(names, results, out, ram, verbose):
    print("Toolchain matrix, %s build, %d example(s), output in %s\n" % (
        "RAM" if ram else "flash", len(names), relative(out)))

    n = len(names)
    header = ("%-28s %7s %12s %13s %7s" % (
        "compiler + assembler + linker", "ELF", "GNU objcopy", "llvm-objcopy",
        "checks"))
    print(header)
    keys = [c.key for c in results[names[0]]]
    for key in keys:
        combos = [next(c for c in results[name] if c.key == key) for name in names]
        if combos[0].invalid:
            print("%-28s %7s %12s %13s %7s  invalid" % (
                (combos[0].label,) + ("-",) * 4))
            continue
        built = sum(c.built for c in combos)
        converted = {tool: sum(c.built and tool not in c.convert_failures
                               for c in combos) for tool in TOOLS}
        checked = sum(c.built and not c.problems for c in combos)
        cells = ["%d/%d" % (x, n) for x in
                 (built, converted["gnu"], converted["llvm"], checked)]
        passed = all(c.ok for c in combos)
        print("%-28s %7s %12s %13s %7s%s" % ((combos[0].label,) + tuple(cells) +
                                             ("" if passed else "  FAIL",)))

    # Failures, grouped by the stage that failed and the tools it involves
    groups = {}  # (title) -> {"examples": set, "messages": [], "first": err}
    for name in names:
        seen = set()
        for combo in results[name]:
            if combo.invalid:
                continue
            entries = []
            if combo.failure is not None:
                error = combo.failure
                if id(error) in seen:
                    continue
                seen.add(id(error))
                stage = error.stage
                tools = {"compile": COMPILER_NAME[combo.cc],
                         "assemble": "%s output through %s" % (
                             COMPILER_NAME[combo.cc], ASSEMBLER_NAME[combo.asm]),
                         "link": combo.label}[stage]
                entries.append(("%s failed: %s" % (stage, tools), error))
            for tool, error in combo.convert_failures.items():
                entries.append(("convert failed: %s, ELF from %s" % (
                    OBJCOPY_NAME[tool], combo.label), error))
            for problem in combo.problems:
                entries.append(("check failed: %s" % combo.label, problem))
            for title, item in entries:
                group = groups.setdefault(title, {"examples": set(), "messages": [],
                                                  "first": None})
                group["examples"].add(name)
                if isinstance(item, StageError):
                    group["messages"].extend(error_messages(item.output))
                    if group["first"] is None:
                        group["first"] = (name, item)
                else:
                    group["messages"].append(item)
    if groups:
        print("\nFailures:")
        for title, group in groups.items():
            examples = sorted(group["examples"])
            where = (examples[0] if len(examples) == 1 else
                     "%d examples" % len(examples) if len(examples) == n and n > 3
                     else ", ".join(examples))
            print("  %s (%s)" % (title, where))
            for line in summarize(group["messages"]):
                print("      " + line)
            if group["first"] is not None:
                name, error = group["first"]
                print("      log: %s/%s.log" % (relative(error.cwd), error.stage
                      if error.stage != "convert" else
                      "convert-" + ("llvm" if "llvm-objcopy" in error.cmd[0] else "gnu")))
                if verbose:
                    print("      $ %s" % shlex.join(error.cmd))
                    for line in error.output.splitlines():
                        print("      | " + line)

    # Information: which stages change the image
    print("\nIdentical images (information, not a check):")
    for vary, what in (("asm", "GNU as and LLVM as, same compiler and linker"),
                       ("ld", "GNU ld and ld.lld, same compiler and assembler"),
                       ("cc", "gcc and clang, same assembler and linker")):
        same = different = 0
        for name in names:
            s, d = compare(results[name], vary)
            same += len(s)
            different += len(d)
        compared = same + different
        if compared:
            print("  %s: %d of %d pairs" % (what, same, compared))
        else:
            print("  %s: no valid pair" % what)

    valid = [c for r in results.values() for c in r if not c.invalid]
    elfs = len(valid)
    passed = sum(1 for c in valid if c.ok)
    print("\n%d of %d mixes passed (%d examples x %d compiler, assembler and "
          "linker mixes, each converted by 2 objcopy tools to 3 formats; "
          "%d invalid mixes not built)" % (
              passed, elfs, n, elfs // n, len(INVALID_MIXES)))
    return passed == elfs


def main():
    parser = argparse.ArgumentParser(
        description="Build the MPC5744P C examples with every mix of GNU and "
                    "LLVM compiler, assembler, linker and objcopy.")
    parser.add_argument("-e", "--example", action="append", default=[],
                        help="only this example (repeatable)")
    parser.add_argument("--ram", action="store_true", help="RAM build (RAM=1)")
    parser.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("-o", "--out", type=Path,
                        default=REPO / "build" / "toolchain-matrix")
    parser.add_argument("-v", "--verbose", action="store_true",
                        help="print the full output of each failed command")
    args = parser.parse_args()

    # Example name -> directory; the names are unique across the categories
    example_dirs = {p.parent.name: p.parent
                    for p in EXAMPLES_DIR.glob("*/*/Makefile")
                    if p.parent.name not in NOT_IN_MATRIX}
    available = sorted(example_dirs)
    names = args.example or available
    unknown = [n for n in names if n not in available]
    if unknown:
        print("unknown example(s): %s\navailable: %s" % (
            " ".join(unknown), " ".join(available)), file=sys.stderr)
        return 2
    out = args.out.resolve() / ("ram" if args.ram else "flash")

    results = {}
    with concurrent.futures.ThreadPoolExecutor(max(1, args.jobs)) as pool:
        futures = {pool.submit(build_example, example_dirs[n], out / n,
                               args.ram): n for n in names}
        try:
            for future in concurrent.futures.as_completed(futures):
                results[futures[future]] = future.result()
        except SetupError as error:
            print(error, file=sys.stderr)
            pool.shutdown(cancel_futures=True)
            return 2

    return 0 if report(names, results, out, args.ram, args.verbose) else 1


if __name__ == "__main__":
    sys.exit(main())
