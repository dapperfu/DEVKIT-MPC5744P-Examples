"""Write the static RAM report for a Heartbeats link.

Section totals come from ``llvm-size``. Named task stacks and control
blocks come from ``nm``. The startup stack is the linker ``__STACK_SIZE``.
"""

from __future__ import annotations

import subprocess
import sys

SRAM_BYTES = 384 * 1024


def nm_sizes(nm: str, elf: str) -> list[tuple[str, int]]:
    """Return ``(name, size)`` for defined symbols that have a size.

    Parameters
    ----------
    nm : str
        Path of ``nm`` or ``llvm-nm``.
    elf : str
        Path of the linked image.

    Returns
    -------
    list of (str, int)
        Symbol name and size in bytes, address order not preserved.
    """
    output = subprocess.check_output(
        [nm, "-S", "--defined-only", elf], text=True
    )
    found: list[tuple[str, int]] = []
    for line in output.splitlines():
        parts = line.split()
        if len(parts) < 4:
            continue
        try:
            size = int(parts[1], 16)
        except ValueError:
            continue
        found.append((parts[-1], size))
    return found


def section_sizes(size_tool: str, elf: str) -> dict[str, int]:
    """Return the size of each ELF section.

    Parameters
    ----------
    size_tool : str
        Path of ``size`` or ``llvm-size``.
    elf : str
        Path of the linked image.

    Returns
    -------
    dict of str to int
        Section name to size in bytes.
    """
    output = subprocess.check_output([size_tool, "-A", "-d", elf], text=True)
    sizes: dict[str, int] = {}
    for line in output.splitlines():
        parts = line.split()
        if len(parts) < 2:
            continue
        if parts[1].isdigit():
            sizes[parts[0]] = int(parts[1])
    return sizes


def stack_bytes(map_path: str) -> int:
    """Read ``__STACK_SIZE`` from a linker map.

    Parameters
    ----------
    map_path : str
        Path of the map written by the link.

    Returns
    -------
    int
        Startup stack in bytes, or 4096 when the map does not say.
    """
    with open(map_path, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if "__STACK_SIZE" in line and "=" in line:
                tail = line.split("=", 1)[1]
                digits = []
                for char in tail.strip():
                    if char.isdigit():
                        digits.append(char)
                    elif digits:
                        break
                if digits:
                    return int("".join(digits))
    return 4096


def is_accounted(name: str) -> bool:
    """Return true for a Heartbeats stack, control block, or queue buffer.

    Parameters
    ----------
    name : str
        Symbol name.

    Returns
    -------
    bool
        True when the symbol is one of the named static objects.
    """
    return name.startswith("heartbeat_") and (
        name.endswith("_stack")
        or name.endswith("_tcb")
        or name.endswith("_storage")
        or name.endswith("_sem")
    )


def main(argv: list[str]) -> int:
    """Write the report to stdout and to the path in ``argv``.

    Parameters
    ----------
    argv : list of str
        ``NM SIZE ELF MAP REPORT``.

    Returns
    -------
    int
        0 when the report is written, 2 when the arguments are wrong.
    """
    if len(argv) != 6:
        print(
            "usage: ram_report.py NM SIZE ELF MAP REPORT",
            file=sys.stderr,
        )
        return 2
    nm_tool, size_tool, elf, map_path, report_path = argv[1:]
    symbols = sorted(
        (name, size)
        for name, size in nm_sizes(nm_tool, elf)
        if is_accounted(name)
    )
    sections = section_sizes(size_tool, elf)
    data_bytes = sections.get(".data", 0)
    bss_bytes = sections.get(".bss", 0)
    startup = stack_bytes(map_path)
    named = sum(size for _, size in symbols)
    sram_used = data_bytes + bss_bytes
    lines = [
        "Heartbeats static RAM",
        "",
        "Named objects:",
    ]
    for name, size in symbols:
        lines.append(f"  {name}: {size} bytes")
    lines.extend(
        [
            f"  named total: {named} bytes",
            "",
            f".data: {data_bytes} bytes",
            f".bss: {bss_bytes} bytes (task stacks, TCBs, kernel lists, queue storage)",
            f"SRAM used (.data + .bss): {sram_used} bytes",
            f"SRAM size: {SRAM_BYTES} bytes",
            f"SRAM remaining: {SRAM_BYTES - sram_used} bytes",
            f"startup / interrupt stack (local DMEM): {startup} bytes",
            "",
            "Stack high-water marks are sampled at run time into heartbeat_diag.",
        ]
    )
    text = "\n".join(lines) + "\n"
    sys.stdout.write(text)
    with open(report_path, "w", encoding="utf-8") as handle:
        handle.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
