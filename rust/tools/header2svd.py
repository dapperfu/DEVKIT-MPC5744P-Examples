#!/usr/bin/env python3
"""Generate a CMSIS-SVD description of the MPC5744P from NXP's C header.

NXP ships the MPC5744P register map as a C header (``MPC5744P.h``, rev 6.0.0)
rather than as an SVD file. The header is machine generated and regular:

* ``typedef union X_union_tag { vuintN_t R; struct { bitfields } B; } X_tag;``
  is one N-bit register. Bitfields are declared most-significant first, as
  the big-endian PowerPC EABI allocates them.
* ``typedef union X_union_tag { A_tag A; B_tag B; } X_tag;`` overlays
  alternative views of the same address (``SPI.PUSHR.PUSHR``,
  ``SPI.PUSHR.PUSHR_SLAVE``, ``CAN.MB[n].DATA.B[i]``, ...).
* ``typedef struct X_struct_tag { ... } X_tag;`` is a register cluster.
* ``struct X_tag { ... };`` is a module, and
  ``#define NAME (*(volatile struct X_tag *) 0xADDR)`` places an instance.

This script turns that into an SVD file that svd2rust turns into the
``mpc5744p`` peripheral access crate. Register and field names keep the
header's spelling, so ``SIUL2.MSCR[43].B.OBE`` in C becomes
``siul2.mscr(43)...obe()`` in Rust. Every offset the script computes is
checked against clang's layout of the same header for
``powerpc-unknown-eabi`` (``--check``).

Usage:
    header2svd.py HEADER [SUPPLEMENT ...] -o MPC5744P.svd [--check]
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
import xml.sax.saxutils as su

RAW_TYPES = {
    "vuint8_t": 8, "vuint16_t": 16, "vuint32_t": 32,
    "vint8_t": 8, "vint16_t": 16, "vint32_t": 32,
    "uint8_t": 8, "uint16_t": 16, "uint32_t": 32,
    "int8_t": 8, "int16_t": 16, "int32_t": 32,
}

COMMENT = re.compile(r"/\*(.*?)\*/")


def clean_comment(text):
    m = COMMENT.search(text)
    if not m:
        return ""
    return " ".join(m.group(1).split())


def strip_comment(text):
    return COMMENT.sub("", text).strip()


class Register:
    """A union of a raw value ``R`` and its bitfields ``B``."""

    def __init__(self, name, width, desc):
        self.name = name
        self.width = width
        self.desc = desc
        self.fields = []  # (name, lsb_offset, width, desc)

    @property
    def size(self):
        return self.width // 8

    @property
    def align(self):
        return self.size


class Raw:
    """A bare integer member such as ``vuint8_t B[8]``."""

    def __init__(self, width):
        self.width = width
        self.name = None
        self.desc = ""

    @property
    def size(self):
        return self.width // 8

    @property
    def align(self):
        return self.size


class Member:
    def __init__(self, name, typ, count, desc, offset=0):
        self.name = name
        self.typ = typ  # type name (str) until resolved
        self.count = count  # None for a scalar
        self.desc = desc
        self.offset = offset


class Struct:
    def __init__(self, name, desc):
        self.name = name
        self.desc = desc
        self.members = []
        self.size = None
        self.align = None


class Union:
    """Alternative views of one address range."""

    def __init__(self, name, desc):
        self.name = name
        self.desc = desc
        self.members = []
        self.size = None
        self.align = None


MEMBER = re.compile(r"^([A-Za-z_][A-Za-z_0-9]*)\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:\[\s*(\d+)\s*\])?\s*;$")
BITFIELD = re.compile(r"^(v?u?int(?:8|16|32)_t)\s+([A-Za-z_][A-Za-z_0-9]*)?\s*:\s*(\d+)\s*;$")
INSTANCE = re.compile(r"^#define\s+([A-Za-z_][A-Za-z_0-9]*)\s+\(\*\(volatile\s+struct\s+([A-Za-z_][A-Za-z_0-9]*)\s*\*\)\s*(0x[0-9A-Fa-f]+)UL\)")


class Parser:
    def __init__(self):
        self.types = {}
        self.instances = []  # (name, struct type, address)

    def parse(self, path):
        with open(path, encoding="latin-1") as f:
            lines = [l.rstrip("\r\n") for l in f]
        i = 0
        while i < len(lines):
            line = lines[i]
            s = line.strip()
            m = re.match(r"^typedef\s+union\s+([A-Za-z_0-9]+)_union_tag\s*\{(.*)$", s)
            if m:
                i = self.parse_union(m.group(1), clean_comment(m.group(2)), lines, i + 1)
                continue
            m = re.match(r"^typedef\s+struct\s+([A-Za-z_0-9]+)_struct_tag\s*\{(.*)$", s)
            if m:
                i = self.parse_struct(m.group(1), clean_comment(m.group(2)), lines, i + 1, typedef=True)
                continue
            m = re.match(r"^struct\s+([A-Za-z_0-9]+)_tag\s*\{(.*)$", s)
            if m:
                i = self.parse_struct(m.group(1), clean_comment(m.group(2)), lines, i + 1, typedef=False)
                continue
            m = INSTANCE.match(s)
            if m:
                self.instances.append((m.group(1), m.group(2)[:-len("_tag")], int(m.group(3), 16)))
            i += 1

    def parse_union(self, name, desc, lines, i):
        body = []
        while True:
            s = lines[i].strip()
            i += 1
            m = re.match(r"^\}\s*([A-Za-z_0-9]+)_tag\s*;", s)
            if m:
                if m.group(1) != name:
                    raise SystemExit(f"union {name} closed as {m.group(1)}")
                break
            body.append(s)
        code = [strip_comment(b) for b in body]
        if code and re.match(r"^v?u?int(8|16|32)_t\s+R\s*;$", code[0]):
            width = RAW_TYPES[code[0].split()[0]]
            reg = Register(name, width, desc)
            if code[1] != "struct {":
                raise SystemExit(f"union {name}: expected bitfield struct, got {code[1]!r}")
            pos = 0  # bits taken from the most significant end
            j = 2
            while not code[j].startswith("}"):
                m = BITFIELD.match(code[j])
                if not m:
                    raise SystemExit(f"union {name}: bad bitfield {body[j]!r}")
                fname, fwidth = m.group(2), int(m.group(3))
                if fname:
                    reg.fields.append((fname, width - pos - fwidth, fwidth, clean_comment(body[j])))
                pos += fwidth
                j += 1
            if code[j] != "} B;":
                raise SystemExit(f"union {name}: expected '}} B;', got {code[j]!r}")
            if pos != width:
                raise SystemExit(f"union {name}: bitfields cover {pos} of {width} bits")
            if any(c for c in code[j + 1:]):
                raise SystemExit(f"union {name}: unexpected members after B")
            self.types[name] = reg
        else:
            u = Union(name, desc)
            for b, c in zip(body, code):
                if not c:
                    continue
                m = MEMBER.match(c)
                if not m:
                    raise SystemExit(f"union {name}: bad member {b!r}")
                u.members.append(Member(m.group(2), m.group(1), int(m.group(3)) if m.group(3) else None, clean_comment(b)))
            self.types[name] = u
        return i

    def parse_struct(self, name, desc, lines, i, typedef):
        st = Struct(name, desc)
        while True:
            raw = lines[i]
            s = raw.strip()
            i += 1
            if typedef:
                m = re.match(r"^\}\s*([A-Za-z_0-9]+)_tag\s*;", s)
                if m:
                    if m.group(1) != name:
                        raise SystemExit(f"struct {name} closed as {m.group(1)}")
                    break
            elif s.startswith("};"):
                break
            c = strip_comment(s)
            if not c:
                continue
            m = MEMBER.match(c)
            if not m:
                raise SystemExit(f"struct {name}: bad member {raw!r}")
            st.members.append(Member(m.group(2), m.group(1), int(m.group(3)) if m.group(3) else None, clean_comment(s)))
        self.types[name] = st
        return i

    def resolve(self, tname):
        if tname in RAW_TYPES:
            return Raw(RAW_TYPES[tname])
        if not tname.endswith("_tag") or tname[:-4] not in self.types:
            raise SystemExit(f"unknown type {tname}")
        return self.types[tname[:-4]]

    def layout(self, t):
        """Compute member offsets, size and alignment (C rules)."""
        if isinstance(t, (Register, Raw)) or t.size is not None:
            return
        offset = 0
        align = 1
        for m in t.members:
            m.typ = self.resolve(m.typ) if isinstance(m.typ, str) else m.typ
            self.layout(m.typ)
            n = m.count or 1
            a = m.typ.align
            align = max(align, a)
            if isinstance(t, Struct):
                if offset % a:
                    offset += a - offset % a
                m.offset = offset
                offset += m.typ.size * n
            else:
                m.offset = 0
                offset = max(offset, m.typ.size * n)
        if offset % align:
            offset += align - offset % align
        t.size = offset
        t.align = align


def is_reserved(member):
    return "reserved" in member.name.lower()


def flatten_union(member):
    """Whether a union of register views is emitted as overlapping registers.

    svd2rust cannot name a cluster after one of its own registers, which is
    the case of ``SPI_n.PUSHR`` (views ``PUSHR`` and ``PUSHR_SLAVE``). Its
    views become registers of the parent at the union's offset, so
    ``SPI_1.PUSHR.PUSHR`` in C is ``spi_1.pushr()`` in Rust.
    """
    t = member.typ
    return (isinstance(t, Union) and not member.count
            and all(isinstance(a.typ, (Register, Raw)) for a in t.members)
            and any(a.name.upper() == member.name.upper() for a in t.members))


def esc(text):
    return su.escape(text, {'"': "&quot;"})


class Emitter:
    def __init__(self):
        self.out = []

    def w(self, depth, text):
        self.out.append("  " * depth + text)

    def desc(self, depth, text, fallback):
        self.w(depth, f"<description>{esc(text or fallback)}</description>")

    def dim(self, depth, count, increment):
        self.w(depth, f"<dim>{count}</dim>")
        self.w(depth, f"<dimIncrement>0x{increment:X}</dimIncrement>")

    def register(self, depth, member, reg, base):
        name = member.name + ("[%s]" if member.count else "")
        self.w(depth, "<register>")
        if member.count:
            self.dim(depth + 1, member.count, reg.size)
        self.w(depth + 1, f"<name>{name}</name>")
        self.desc(depth + 1, member.desc or getattr(reg, "desc", ""), member.name)
        self.w(depth + 1, f"<addressOffset>0x{base + member.offset:X}</addressOffset>")
        self.w(depth + 1, f"<size>{reg.width}</size>")
        self.w(depth + 1, "<access>read-write</access>")
        self.w(depth + 1, "<resetValue>0x0</resetValue>")
        self.w(depth + 1, f"<resetMask>0x{(1 << reg.width) - 1:X}</resetMask>")
        # The header restricts no values (as `.R = x` in C), so every
        # register takes any value and svd2rust makes W::set() safe.
        self.w(depth + 1, "<writeConstraint><range>"
               f"<minimum>0</minimum><maximum>{(1 << reg.width) - 1}</maximum>"
               "</range></writeConstraint>")
        fields = getattr(reg, "fields", [])
        if fields:
            self.w(depth + 1, "<fields>")
            seen = {}
            for fname, lsb, width, fdesc in sorted(fields, key=lambda f: f[1]):
                key = fname.upper()
                if key in seen:
                    seen[key] += 1
                    fname = f"{fname}_{seen[key]}"
                else:
                    seen[key] = 0
                self.w(depth + 2, "<field>")
                self.w(depth + 3, f"<name>{fname}</name>")
                self.desc(depth + 3, fdesc, fname)
                self.w(depth + 3, f"<bitOffset>{lsb}</bitOffset>")
                self.w(depth + 3, f"<bitWidth>{width}</bitWidth>")
                self.w(depth + 3, "<writeConstraint><range>"
                       f"<minimum>0</minimum><maximum>{(1 << width) - 1}</maximum>"
                       "</range></writeConstraint>")
                self.w(depth + 2, "</field>")
            self.w(depth + 1, "</fields>")
        self.w(depth, "</register>")

    def cluster(self, depth, member, typ, base):
        name = member.name + ("[%s]" if member.count else "")
        self.w(depth, "<cluster>")
        if member.count:
            self.dim(depth + 1, member.count, typ.size)
        self.w(depth + 1, f"<name>{name}</name>")
        self.desc(depth + 1, member.desc or typ.desc, member.name)
        self.w(depth + 1, f"<addressOffset>0x{base + member.offset:X}</addressOffset>")
        self.members(depth + 1, typ, 0)
        self.w(depth, "</cluster>")

    def members(self, depth, typ, base):
        for m in typ.members:
            if is_reserved(m):
                continue
            if isinstance(m.typ, (Register, Raw)):
                self.register(depth, m, m.typ, base)
            elif flatten_union(m):
                for alt in m.typ.members:
                    self.register(depth, Member(alt.name, alt.typ, alt.count, alt.desc, m.offset + alt.offset),
                                  alt.typ, base)
            else:
                self.cluster(depth, m, m.typ, base)


def emit_svd(parser, device_desc):
    e = Emitter()
    e.w(0, '<?xml version="1.0" encoding="utf-8"?>')
    e.w(0, "<!-- Generated by rust/tools/header2svd.py from NXP MPC5744P.h rev 6.0.0. Do not edit. -->")
    e.w(0, '<device schemaVersion="1.3" xmlns:xs="http://www.w3.org/2001/XMLSchema-instance" '
        'xs:noNamespaceSchemaLocation="CMSIS-SVD.xsd">')
    e.w(1, "<vendor>NXP</vendor>")
    e.w(1, "<name>MPC5744P</name>")
    e.w(1, "<version>6.0.0</version>")
    e.desc(1, device_desc, "MPC5744P")
    e.w(1, "<addressUnitBits>8</addressUnitBits>")
    e.w(1, "<width>32</width>")
    e.w(1, "<size>32</size>")
    e.w(1, "<access>read-write</access>")
    e.w(1, "<resetValue>0x0</resetValue>")
    e.w(1, "<resetMask>0xFFFFFFFF</resetMask>")
    e.w(1, "<peripherals>")
    first = {}
    for name, tname, addr in parser.instances:
        st = parser.types[tname]
        parser.layout(st)
        if tname in first:
            e.w(2, f'<peripheral derivedFrom="{first[tname]}">')
            e.w(3, f"<name>{name}</name>")
            e.w(3, f"<baseAddress>0x{addr:08X}</baseAddress>")
            e.w(2, "</peripheral>")
            continue
        first[tname] = name
        e.w(2, "<peripheral>")
        e.w(3, f"<name>{name}</name>")
        e.desc(3, st.desc, f"{name} module")
        e.w(3, f"<groupName>{tname}</groupName>")
        e.w(3, f"<baseAddress>0x{addr:08X}</baseAddress>")
        e.w(3, "<addressBlock>")
        e.w(4, "<offset>0x0</offset>")
        e.w(4, f"<size>0x{st.size:X}</size>")
        e.w(4, "<usage>registers</usage>")
        e.w(3, "</addressBlock>")
        e.w(3, "<registers>")
        e.members(4, st, 0)
        e.w(3, "</registers>")
        e.w(2, "</peripheral>")
    e.w(1, "</peripherals>")
    e.w(0, "</device>")
    return "\n".join(e.out) + "\n"


def check_layout(parser, sources, clang):
    """Compile static assertions of every offset with clang for big-endian PPC."""
    asserts = []

    def walk(typ, ctype, path, base):
        for m in typ.members:
            if is_reserved(m):
                continue
            expr = f"{path}{m.name}" if path else m.name
            asserts.append(f"_Static_assert(__builtin_offsetof({ctype}, {expr}) == {base + m.offset}, \"{ctype} {expr}\");")
            if isinstance(m.typ, (Struct, Union)):
                walk(m.typ, ctype, f"{expr}{'[0]' if m.count else ''}.", base + m.offset)

    seen = set()
    for name, tname, addr in parser.instances:
        if tname in seen:
            continue
        seen.add(tname)
        st = parser.types[tname]
        parser.layout(st)
        ctype = f"struct {tname}_tag"
        asserts.append(f"_Static_assert(sizeof({ctype}) == {st.size}, \"sizeof {ctype}\");")
        walk(st, ctype, "", 0)
    with tempfile.TemporaryDirectory() as d:
        src = os.path.join(d, "check.c")
        with open(src, "w") as f:
            f.write("#include <stdint.h>\n")
            f.write("typedef volatile uint8_t vuint8_t; typedef volatile uint16_t vuint16_t; typedef volatile uint32_t vuint32_t;\n")
            f.write("typedef volatile int8_t vint8_t; typedef volatile int16_t vint16_t; typedef volatile int32_t vint32_t;\n")
            for s in sources:
                with open(s, encoding="latin-1") as h:
                    text = h.read()
                text = re.sub(r'#include\s+"typedefs.h"', "", text)
                f.write(text + "\n")
            f.write("\n".join(asserts) + "\n")
        r = subprocess.run([clang, "--target=powerpc-unknown-eabi", "-ffreestanding", "-fsyntax-only",
                            "-Wno-everything", src], capture_output=True, text=True)
        if r.returncode:
            sys.stderr.write(r.stderr[:4000])
            raise SystemExit("layout check failed")
    return len(asserts)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("headers", nargs="+", help="MPC5744P.h, then supplements")
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--check", action="store_true", help="verify offsets with clang")
    ap.add_argument("--clang", default=os.environ.get("CLANG", "clang"))
    args = ap.parse_args()
    p = Parser()
    for h in args.headers:
        p.parse(h)
    for _, tname, _ in p.instances:
        p.layout(p.types[tname])
    if args.check:
        n = check_layout(p, args.headers, args.clang)
        print(f"layout: {n} offsets agree with clang", file=sys.stderr)
    svd = emit_svd(p, "MPC5744P: e200z4251n3 (VLE) microcontroller for chassis and safety")
    with open(args.output, "w") as f:
        f.write(svd)
    print(f"{len(p.instances)} peripherals written to {args.output}", file=sys.stderr)


if __name__ == "__main__":
    main()
