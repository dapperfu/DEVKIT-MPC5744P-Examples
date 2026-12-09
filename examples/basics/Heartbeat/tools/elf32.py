"""Minimal reader and patcher for 32-bit big-endian ELF images.

Only what the Heartbeat tools need: section headers, symbols from ``nm``,
and turning a virtual address into a file offset so that a constant in
flash can be patched in a copy of the image (the SIL rollover tests).
Standard library only.
"""

from __future__ import annotations

import struct
import subprocess
from dataclasses import dataclass
from pathlib import Path

SHT_NOBITS = 8
SHF_ALLOC = 0x2


@dataclass(frozen=True)
class Section:
    """One section header.

    Attributes
    ----------
    name : str
        Section name from the section header string table.
    addr : int
        Virtual address.
    offset : int
        Offset of the contents in the file.
    size : int
        Size in bytes.
    type : int
        ``sh_type``; ``SHT_NOBITS`` sections have no contents in the file.
    flags : int
        ``sh_flags``.
    """

    name: str
    addr: int
    offset: int
    size: int
    type: int
    flags: int


@dataclass(frozen=True)
class Symbol:
    """One symbol as ``nm -S`` lists it.

    Attributes
    ----------
    name : str
        Symbol name.
    addr : int
        Address.
    size : int
        Size in bytes (0 when nm gives none).
    kind : str
        nm's one-letter type (``b``, ``B``, ``d``, ``D``, ``r``, ``T``...).
    """

    name: str
    addr: int
    size: int
    kind: str


def sections(elf: Path) -> list[Section]:
    """Read the section headers of a 32-bit big-endian ELF file.

    Parameters
    ----------
    elf : Path
        The ELF file.

    Returns
    -------
    list[Section]
        Every section, in header order.

    Raises
    ------
    ValueError
        If the file is not a 32-bit big-endian ELF file.
    """
    data = elf.read_bytes()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 2:
        raise ValueError(f"{elf}: not a 32-bit big-endian ELF file")
    shoff, = struct.unpack_from(">I", data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from(">HHH", data, 0x2E)
    raw = [struct.unpack_from(">IIIIIIIIII", data, shoff + i * shentsize)
           for i in range(shnum)]
    strtab_off = raw[shstrndx][4]

    def name_at(off: int) -> str:
        end = data.index(b"\0", strtab_off + off)
        return data[strtab_off + off:end].decode()

    return [Section(name_at(h[0]), h[3], h[4], h[5], h[1], h[2]) for h in raw]


def symbols(nm: str, elf: Path) -> dict[str, Symbol]:
    """List the defined symbols of an ELF file with ``nm -S``.

    Parameters
    ----------
    nm : str
        An nm that reads the file (GNU nm or llvm-nm).
    elf : Path
        The ELF file.

    Returns
    -------
    dict[str, Symbol]
        Symbols by name. A name defined twice (local statics of two files)
        keeps the first.
    """
    out = subprocess.run([nm, "-S", "--defined-only", str(elf)],
                         check=True, capture_output=True, text=True).stdout
    found: dict[str, Symbol] = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 4:
            addr, size, kind, name = parts
            sym = Symbol(name, int(addr, 16), int(size, 16), kind)
        elif len(parts) == 3:
            addr, kind, name = parts
            sym = Symbol(name, int(addr, 16), 0, kind)
        else:
            continue
        found.setdefault(name, sym)
    return found


def file_offset(elf: Path, addr: int, length: int) -> int:
    """Turn a virtual address of initialised contents into a file offset.

    Parameters
    ----------
    elf : Path
        The ELF file.
    addr : int
        Virtual address.
    length : int
        Number of bytes that must lie in the same section.

    Returns
    -------
    int
        Offset of ``addr`` in the file.

    Raises
    ------
    ValueError
        If no allocated section with contents holds the range.
    """
    for sec in sections(elf):
        if (sec.flags & SHF_ALLOC and sec.type != SHT_NOBITS
                and sec.addr <= addr and addr + length <= sec.addr + sec.size):
            return sec.offset + (addr - sec.addr)
    raise ValueError(f"0x{addr:08x}+{length} is in no loaded section of {elf}")


def patch(elf: Path, out: Path, addr: int, data: bytes) -> None:
    """Write a copy of an ELF file with bytes replaced at an address.

    Parameters
    ----------
    elf : Path
        The original ELF file; it is not changed.
    out : Path
        The patched copy.
    addr : int
        Virtual address of the first byte to replace.
    data : bytes
        The new bytes.
    """
    image = bytearray(elf.read_bytes())
    off = file_offset(elf, addr, len(data))
    image[off:off + len(data)] = data
    out.write_bytes(bytes(image))
