"""Check dbc/heartbeats.dbc against the requirements with cantools.

Verifies: HB-DBC-001, HB-CAN-002, HB-CAN-003, HB-CAN-004, HB-CAN-005,
HB-CAN-006
"""

from __future__ import annotations

from pathlib import Path

import cantools
import pytest
from cantools.database.can.database import Database

DBC = Path(__file__).resolve().parent.parent / "dbc" / "heartbeats.dbc"

# name: (identifier, length, signal bits, cycle time in ms)
MESSAGES: dict[str, tuple[int, int, int, int]] = {
    "Heartbeat_U32_Inc": (0x101, 4, 32, 10),
    "Heartbeat_U16_Inc": (0x102, 2, 16, 100),
    "Heartbeat_U8_Inc": (0x104, 1, 8, 1000),
    "Heartbeat_U8_Dec": (0x105, 1, 8, 2000),
}


@pytest.fixture(scope="module")
def db() -> Database:
    """Load the DBC file strictly.

    Returns
    -------
    Database
        The CAN database.
    """
    loaded = cantools.database.load_file(str(DBC), strict=True)
    assert isinstance(loaded, Database)
    return loaded


def test_only_the_four_messages(db: Database) -> None:
    """The file has exactly the four heartbeat messages."""
    assert sorted(m.name for m in db.messages) == sorted(MESSAGES)
    assert [n.name for n in db.nodes] == ["MPC5744P"]


@pytest.mark.parametrize("name", sorted(MESSAGES))
def test_message(db: Database, name: str) -> None:
    """Identifier, length, sender, cycle time and the one signal."""
    frame_id, length, bits, cycle = MESSAGES[name]
    msg = db.get_message_by_name(name)
    assert msg.frame_id == frame_id
    assert not msg.is_extended_frame
    assert msg.length == length
    assert msg.senders == ["MPC5744P"]
    assert msg.cycle_time == cycle
    assert [s.name for s in msg.signals] == ["Counter"]
    sig = msg.signals[0]
    assert sig.byte_order == "big_endian"
    assert not sig.is_signed
    assert sig.length == bits
    assert sig.minimum == 0 and sig.maximum == 2 ** bits - 1


@pytest.mark.parametrize("name,payload,value", [
    ("Heartbeat_U32_Inc", bytes([0x00, 0x00, 0x00, 0x01]), 1),
    ("Heartbeat_U32_Inc", bytes([0x12, 0x34, 0x56, 0x78]), 0x12345678),
    ("Heartbeat_U32_Inc", bytes([0xFF, 0xFF, 0xFF, 0xFF]), 4294967295),
    ("Heartbeat_U16_Inc", bytes([0x01, 0x02]), 0x0102),
    ("Heartbeat_U8_Inc", bytes([0x01]), 1),
    ("Heartbeat_U8_Dec", bytes([0xFE]), 254),
])
def test_decode_matches_firmware_encoding(db: Database, name: str,
                                          payload: bytes, value: int) -> None:
    """The DBC decodes the firmware's most-significant-byte-first payloads."""
    decoded = db.decode_message(name, payload)
    assert isinstance(decoded, dict)
    assert decoded["Counter"] == value
    assert db.encode_message(name, {"Counter": value}) == payload
