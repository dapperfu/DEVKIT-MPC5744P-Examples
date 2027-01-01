"""Decode Heartbeats frames with ``Heartbeats-cursor.dbc``.

The bytes here are the same vectors ``tests/test_serialization.c`` expects
from the firmware codec.
"""

from __future__ import annotations

import pathlib

import cantools.database

ROOT = pathlib.Path(__file__).resolve().parents[1]
DBC_PATH = ROOT / "Heartbeats-cursor.dbc"

CYCLE_MS = {
    0x101: 10,
    0x102: 100,
    0x104: 1000,
    0x105: 2000,
}


def load_db() -> cantools.database.Database:
    """Load the Heartbeats database.

    Returns
    -------
    cantools.database.Database
        Parsed ``Heartbeats-cursor.dbc``.
    """
    loaded = cantools.database.load_file(str(DBC_PATH))
    assert isinstance(loaded, cantools.database.Database)
    return loaded


def test_messages_and_cycle_times() -> None:
    """Each counter message has its identifier, length and period.

    The periods are the ``GenMsgCycleTime`` attributes a bus tool shows.
    """
    database = load_db()
    specifics = database.dbc
    assert specifics is not None
    assert specifics.attributes["BusType"].value == "CAN"
    assert specifics.attributes["Baudrate"].value == 500000
    for frame_id, period_ms in CYCLE_MS.items():
        message = database.get_message_by_frame_id(frame_id)
        assert message.cycle_time == period_ms
        assert message.is_extended_frame is False
        assert "Counter" in message.signal_tree


def test_big_endian_counter_decode() -> None:
    """A tool reading the DBC recovers the integer the codec would store."""
    database = load_db()
    cases = (
        (0x101, bytes((0x01, 0x02, 0x03, 0x04)), 0x01020304),
        (0x101, bytes((0xFF, 0xFF, 0xFF, 0xFF)), 0xFFFFFFFF),
        (0x101, bytes((0x00, 0x00, 0x00, 0x00)), 0),
        (0x102, bytes((0x12, 0x34)), 0x1234),
        (0x102, bytes((0xFF, 0xFF)), 0xFFFF),
        (0x104, bytes((0xAB,)), 0xAB),
        (0x104, bytes((0x00,)), 0),
        (0x105, bytes((0xFF,)), 255),
        (0x105, bytes((0x00,)), 0),
    )
    for frame_id, payload, counter in cases:
        message = database.get_message_by_frame_id(frame_id)
        assert message.length == len(payload)
        decoded = message.decode(payload)
        assert isinstance(decoded, dict)
        assert decoded["Counter"] == counter
        encoded = message.encode({"Counter": counter})
        assert encoded == payload
