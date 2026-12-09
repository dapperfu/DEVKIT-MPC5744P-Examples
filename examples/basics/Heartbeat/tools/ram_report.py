#!/usr/bin/env python3
"""Static RAM report of the Heartbeat image.

Implements: HB-MEM-005, HB-MEM-006

Every byte of RAM the image uses is placed at link time: the report lists
each task's stack and TCB, the CAN queue and semaphore storage, the
kernel's own variables, the application's other ``.data`` and ``.bss``,
the start-up/interrupt stack, and what is left of each RAM region. With
``--hwm`` it adds the stack high-water marks measured at run time (written
by the SIL tests from ``heartbeat_diag``).

    ram_report.py --nm NM --map Heartbeat.map [--hwm hwm.json] Heartbeat.elf
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from elf32 import Symbol, sections, symbols  # noqa: E402

# RAM regions of platform/MPC5744P/Linker_Files/57xx_flash.ld
REGIONS: dict[str, tuple[int, int]] = {
    "m_data (SRAM)": (0x40000000, 384 * 1024),
    "local_dmem (core 0 data RAM)": (0x50800000, 64 * 1024),
}

# Objects of the FreeRTOS kernel and port
KERNEL_OBJECTS = {"tasks.o", "queue.o", "list.o", "port.o", "portasm.o"}

# Task stack and TCB symbols, with the task's name in heartbeat_diag
TASKS: list[tuple[str, str, str]] = [
    ("CanTxTask", "can_tx_stack", "can_tx_tcb"),
    ("HeartbeatU32Task", "hb_u32_stack", "hb_u32_tcb"),
    ("HeartbeatU16Task", "hb_u16_stack", "hb_u16_tcb"),
    ("LedBlueTask", "led_blue_stack", "led_blue_tcb"),
    ("LedGreenTask", "led_green_stack", "led_green_tcb"),
    ("LedRedTask", "led_red_stack", "led_red_tcb"),
    ("HeartbeatU8IncTask", "hb_u8_inc_stack", "hb_u8_inc_tcb"),
    ("HeartbeatU8DecTask", "hb_u8_dec_stack", "hb_u8_dec_tcb"),
    ("idle", "idle_stack", "idle_tcb"),
]

QUEUE_SYMBOLS = ["can_tx_queue_storage", "can_tx_queue_buf"]
SYNC_SYMBOLS = ["mailbox_sem_buf"]

# lld: "<vma> <lma> <size> <align>         /path/file.o:(.bss.name)"
# GNU ld: " .bss.name   0x40000000   0x10 /path/file.o"
LLD_INPUT = re.compile(r"^\s*[0-9a-f]+\s+[0-9a-f]+\s+([0-9a-f]+)\s+\d+\s+"
                       r"(\S+?\.o)\S*:\((\.[^)]*)\)")
GNU_INPUT = re.compile(r"^\s*(\.\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+\.o)")


def objects_by_section(map_file: Path) -> dict[str, str]:
    """Map each RAM input section name to the object file it came from.

    Parameters
    ----------
    map_file : Path
        Linker map (ld.lld or GNU ld format).

    Returns
    -------
    dict[str, str]
        ``{".bss.name": "file.o"}`` for the ``.data``, ``.bss``, ``.sdata``
        and ``.sbss`` input sections.
    """
    found: dict[str, str] = {}
    for line in map_file.read_text(errors="replace").splitlines():
        m = LLD_INPUT.match(line)
        if m:
            obj, sec = Path(m.group(2)).name, m.group(3)
        else:
            g = GNU_INPUT.match(line)
            if not g:
                continue
            sec, obj = g.group(1), Path(g.group(4)).name
        if re.match(r"\.s?(data|bss)\.", sec):
            found[sec] = obj
    return found


def in_ram(sym: Symbol) -> bool:
    """Whether a symbol lies in one of the RAM regions.

    Parameters
    ----------
    sym : Symbol
        The symbol.

    Returns
    -------
    bool
        True inside a region of ``REGIONS``.
    """
    return any(base <= sym.addr < base + size for base, size in REGIONS.values())


def report(elf: Path, nm: str, map_file: Path,
           hwm: dict[str, int] | None) -> str:
    """Build the report text.

    Parameters
    ----------
    elf : Path
        The linked image.
    nm : str
        nm program that reads it.
    map_file : Path
        Its linker map.
    hwm : dict[str, int] or None
        Measured free stack words per task name, or None.

    Returns
    -------
    str
        The report.
    """
    syms = symbols(nm, elf)
    owner = objects_by_section(map_file)
    lines: list[str] = []
    used: set[str] = set()

    def size(name: str) -> int:
        used.add(name)
        return syms[name].size if name in syms else 0

    lines.append(f"Static RAM report: {elf.name}")
    lines.append("")
    lines.append("Task memory (bytes)")
    lines.append(f"  {'task':<20} {'stack':>6} {'TCB':>5} {'words':>6} "
                 f"{'free min':>9} {'used max':>9}")
    total_stack = total_tcb = 0
    for task, stack, tcb in TASKS:
        s, t = size(stack), size(tcb)
        total_stack += s
        total_tcb += t
        words = s // 4
        if hwm is not None and task in hwm:
            free = hwm[task]
            meas = f"{free:>9} {words - free:>9}"
        else:
            meas = f"{'-':>9} {'-':>9}"
        lines.append(f"  {task:<20} {s:>6} {t:>5} {words:>6} {meas}")
    lines.append(f"  {'total':<20} {total_stack:>6} {total_tcb:>5}")
    if hwm is None:
        lines.append("  free/used: measured words, from a SIL run "
                     "(make sil-test writes tests/build/stack_hwm.json)")
    lines.append("")

    queue = sum(size(n) for n in QUEUE_SYMBOLS)
    sync = sum(size(n) for n in SYNC_SYMBOLS)
    lines.append("CAN transmission (bytes)")
    lines.append(f"  queue storage and control block  {queue:>6}")
    lines.append(f"  mailbox semaphore                {sync:>6}")
    lines.append("")

    kernel = 0
    app = 0
    app_items: list[tuple[str, int]] = []
    for sym in sorted(syms.values(), key=lambda s: s.addr):
        if sym.name in used or not in_ram(sym) or sym.size == 0:
            continue
        if sym.kind.lower() not in ("b", "d", "s", "g"):
            continue
        obj = next((o for sec, o in owner.items()
                    if sec.endswith("." + sym.name)), "")
        if obj in KERNEL_OBJECTS:
            kernel += sym.size
        else:
            app += sym.size
            app_items.append((sym.name, sym.size))
    lines.append(f"Kernel variables (FreeRTOS, port)   {kernel:>6}")
    lines.append(f"Other application .data/.bss       {app:>6}")
    for name, n in app_items:
        lines.append(f"  {name:<32} {n:>6}")
    lines.append("")

    secs = {s.name: s for s in sections(elf)}
    lines.append("Output sections (bytes)")
    for name in (".data", ".sdata", ".sdata2", ".bss", ".sbss", ".stack"):
        if name in secs:
            lines.append(f"  {name:<10} {secs[name].size:>7}  at 0x{secs[name].addr:08x}")
    lines.append("  .stack is the start-up stack (__STACK_SIZE): main() before"
                 " the scheduler, then every interrupt handler")
    lines.append("")

    lines.append("RAM regions (bytes)")
    for region, (base, length) in REGIONS.items():
        allocated = sum(s.size for s in secs.values()
                        if s.flags & 0x2 and base <= s.addr < base + length)
        lines.append(f"  {region:<30} {length:>7} allocated {allocated:>7} "
                     f"remaining {length - allocated:>7}")
    lines.append("")
    lines.append("No heap: configTOTAL_HEAP_SIZE 0, no heap_*.c, __HEAP_SIZE 0.")
    return "\n".join(lines) + "\n"


def main() -> int:
    """Run the report from the command line.

    Returns
    -------
    int
        Exit status.
    """
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("elf", type=Path)
    ap.add_argument("--nm", required=True)
    ap.add_argument("--map", required=True, type=Path)
    ap.add_argument("--hwm", type=Path,
                    help="JSON {task: free stack words} from a SIL run")
    args = ap.parse_args()
    hwm: dict[str, int] | None = None
    if args.hwm is not None and args.hwm.exists():
        hwm = {str(k): int(v) for k, v in json.loads(args.hwm.read_text()).items()}
    sys.stdout.write(report(args.elf, args.nm, args.map, hwm))
    return 0


if __name__ == "__main__":
    sys.exit(main())
