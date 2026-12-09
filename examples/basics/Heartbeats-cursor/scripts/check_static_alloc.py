"""Fail the link result when a dynamic allocator is present.

The Heartbeats image is statically allocated. This script is the build
gate for that rule.
"""

from __future__ import annotations

import subprocess
import sys

FORBIDDEN: frozenset[str] = frozenset(
    {
        "malloc",
        "calloc",
        "realloc",
        "free",
        "pvPortMalloc",
        "vPortFree",
        "ucHeap",
    }
)


def defined_symbols(nm: str, elf: str) -> set[str]:
    """Return defined symbol names in an ELF.

    Parameters
    ----------
    nm : str
        Path of ``nm`` or ``llvm-nm``.
    elf : str
        Path of the linked image.

    Returns
    -------
    set of str
        Symbol names with no address and no type letter.
    """
    output = subprocess.check_output([nm, "--defined-only", elf], text=True)
    names: set[str] = set()
    for line in output.splitlines():
        parts = line.split()
        if len(parts) >= 3:
            names.add(parts[-1])
    return names


def main(argv: list[str]) -> int:
    """Check ``argv`` and reject a linked allocator.

    Parameters
    ----------
    argv : list of str
        Program arguments. ``argv[1]`` is nm, ``argv[2]`` is the ELF.

    Returns
    -------
    int
        0 when the image is clean, 1 when a forbidden symbol is defined,
        2 when the arguments are wrong.
    """
    if len(argv) != 3:
        print("usage: check_static_alloc.py NM ELF", file=sys.stderr)
        return 2
    found = sorted(FORBIDDEN & defined_symbols(argv[1], argv[2]))
    if found:
        print(
            "dynamic allocation symbols linked: " + ", ".join(found),
            file=sys.stderr,
        )
        return 1
    print(
        "static allocation check: malloc, calloc, realloc, free, "
        "pvPortMalloc, vPortFree and ucHeap are absent"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
