"""Import logic-analyzer CSV and SIL binary captures.

Verifies: SQ-ANA-002

SIL timestamps are guest virtual time from the capture record, never host
arrival time.
"""

from __future__ import annotations

import csv
import struct
from pathlib import Path
from typing import BinaryIO, Iterable, TextIO

from analysis.jitter import Edge

# Lossless SIL record: channel u16, level u8, domain u8, t_ns u64 = 12 bytes
# padded to 16 with reserved u32.
SIL_RECORD_FMT = "<HBBQI"
SIL_RECORD_SIZE = struct.calcsize(SIL_RECORD_FMT)
assert SIL_RECORD_SIZE == 16

DOMAIN_GUEST_VIRTUAL = 0
DOMAIN_GUEST_CYCLES = 1
DOMAIN_HOST_WALL = 2


def import_logic_csv(path: Path | str) -> list[Edge]:
    """Load ``time_ns,channel,level`` CSV from a logic analyzer."""
    edges: list[Edge] = []
    with open(path, newline="", encoding="utf-8") as fh:
        reader = csv.DictReader(fh)
        for row in reader:
            edges.append(
                Edge(
                    t_ns=int(row["time_ns"]),
                    channel=str(row["channel"]),
                    level=int(row["level"]),
                )
            )
    return edges


def import_logic_csv_file(fh: TextIO) -> list[Edge]:
    """Load CSV edges from an open text stream."""
    edges: list[Edge] = []
    reader = csv.DictReader(fh)
    for row in reader:
        edges.append(
            Edge(
                t_ns=int(row["time_ns"]),
                channel=str(row["channel"]),
                level=int(row["level"]),
            )
        )
    return edges


def pack_sil_record(
    channel_id: int, level: int, t_ns: int, domain: int = DOMAIN_GUEST_VIRTUAL
) -> bytes:
    """Pack one SIL transition; timestamp is source time before IPC."""
    return struct.pack(SIL_RECORD_FMT, channel_id, level & 1, domain, t_ns, 0)


def unpack_sil_records(
    data: bytes, names: dict[int, str]
) -> list[Edge]:
    """Decode a lossless SIL batch into edges using guest virtual time."""
    edges: list[Edge] = []
    for off in range(0, len(data) - SIL_RECORD_SIZE + 1, SIL_RECORD_SIZE):
        channel_id, level, domain, t_ns, _res = struct.unpack_from(
            SIL_RECORD_FMT, data, off
        )
        if domain != DOMAIN_GUEST_VIRTUAL:
            # Host wall-clock records are emulator metrics, not pin timing.
            continue
        name = names.get(channel_id, f"ch{channel_id}")
        edges.append(Edge(t_ns=t_ns, channel=name, level=level))
    return edges


def read_sil_stream(fh: BinaryIO, names: dict[int, str]) -> list[Edge]:
    """Read all SIL records from a binary file object."""
    return unpack_sil_records(fh.read(), names)


def write_sil_batch(path: Path | str, records: Iterable[bytes]) -> None:
    """Write a lossless binary batch."""
    with open(path, "wb") as fh:
        for rec in records:
            if len(rec) != SIL_RECORD_SIZE:
                raise ValueError(f"SIL record must be {SIL_RECORD_SIZE} bytes")
            fh.write(rec)
