"""Tests for SIL capture packing and regression identity.

Verifies: SQ-ANA-002, SQ-ANA-004
"""

from __future__ import annotations

from analysis.import_capture import (
    DOMAIN_GUEST_VIRTUAL,
    DOMAIN_HOST_WALL,
    pack_sil_record,
    unpack_sil_records,
)
from analysis.jitter import Edge
from analysis.regression import edges_identical


def test_sil_uses_guest_virtual_time_only() -> None:
    batch = (
        pack_sil_record(1, 1, 1000, DOMAIN_GUEST_VIRTUAL)
        + pack_sil_record(1, 0, 2000, DOMAIN_HOST_WALL)
        + pack_sil_record(1, 0, 1250, DOMAIN_GUEST_VIRTUAL)
    )
    edges = unpack_sil_records(batch, {1: "PWM01"})
    assert edges == [
        Edge(1000, "PWM01", 1),
        Edge(1250, "PWM01", 0),
    ]


def test_deterministic_captures_match() -> None:
    a = [Edge(0, "G", 1), Edge(100, "G", 0)]
    b = [Edge(0, "G", 1), Edge(100, "G", 0)]
    assert edges_identical(a, b)
    assert not edges_identical(a, [Edge(0, "G", 1), Edge(101, "G", 0)])
