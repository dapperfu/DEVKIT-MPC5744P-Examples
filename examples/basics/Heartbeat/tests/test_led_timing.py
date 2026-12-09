"""SIL tests of the RGB LED: frequency, duty cycle, polarity, timing.

The harness reports every change of D7's three colours with its virtual
time in nanoseconds: GPIO transition timing, measured outside the
firmware.

Verifies: HB-LED-001 .. HB-LED-006, HB-ACC-002, HB-ACC-003
"""

from __future__ import annotations

import sys
from pathlib import Path
from typing import Any

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sil  # noqa: E402
from conftest import Window  # noqa: E402
from test_heartbeats import stats  # noqa: E402

# colour: (toggle interval ms, frequency Hz)
LED = {"red": (500, 1), "green": (250, 2), "blue": (125, 4)}
JITTER_NS = sil.MS            # HB-ACC-003: 1 ms


def edges_in(run: sil.Run, win: Window, colour: str) -> list[tuple[int, str]]:
    """The changes of one colour inside a window.

    Parameters
    ----------
    run : sil.Run
        Recording.
    win : Window
        Window.
    colour : str
        ``red``, ``green`` or ``blue``.

    Returns
    -------
    list[tuple[int, str]]
        (time ns, ``on``/``off``) in order.
    """
    return [e for e in run.led_edges[colour] if win.has(e[0])]


@pytest.mark.parametrize("colour", sorted(LED))
def test_edges_and_cycles(nominal: sil.Run, window: Window, colour: str,
                          report: dict[str, Any]) -> None:
    """120/240/480 edges and 60/120/240 cycles per 60 s; 1/2/4 Hz."""
    _, hz = LED[colour]
    edges = edges_in(nominal, window, colour)
    ons = [e for e in edges if e[1] == "on"]
    w = window.seconds
    report.setdefault("led_counts", {})[colour] = {
        "edges": len(edges), "cycles": len(ons), "seconds": w,
        "frequency_hz": len(ons) / w}
    assert len(edges) == 2 * hz * w
    assert len(ons) == hz * w
    # Alternating on/off: no glitch, no double edge
    assert all(a[1] != b[1] for a, b in zip(edges, edges[1:]))


@pytest.mark.parametrize("colour", sorted(LED))
def test_half_periods_and_duty(nominal: sil.Run, window: Window, colour: str,
                               report: dict[str, Any]) -> None:
    """Every half period is the toggle interval within 1 ms; 50 % duty."""
    half_ms, _ = LED[colour]
    half = half_ms * sil.MS
    edges = edges_in(nominal, window, colour)
    t = [e[0] for e in edges]
    gaps = [b - a for a, b in zip(t, t[1:])]
    # One cycle per "on" edge that has the next "on" edge after it
    cycles = [(t[i + 1] - t[i], t[i + 2] - t[i])
              for i in range(len(edges) - 2) if edges[i][1] == "on"]
    duty = [on / period for on, period in cycles]
    # Cumulative phase error: edge n against the ideal grid of edge 0
    phase = [ti - t[0] - n * half for n, ti in enumerate(t)]
    report.setdefault("led_timing_ns", {})[colour] = {
        "half_period": stats([float(g) for g in gaps]),
        "duty": stats(duty),
        "phase": stats([float(p) for p in phase])}
    assert all(abs(g - half) <= JITTER_NS for g in gaps), (min(gaps), max(gaps))
    assert all(abs(d - 0.5) <= JITTER_NS / (2 * half) for d in duty)
    on_total = sum(on for on, _ in cycles)
    period_total = sum(period for _, period in cycles)
    # Overall 50 % within 0.1 %: the on and off edges of a colour fall on
    # ticks where different tasks release first, a fixed offset of tens
    # of microseconds
    assert abs(on_total / period_total - 0.5) < 1e-3
    assert max(abs(p) for p in phase) <= JITTER_NS


def test_all_off_before_start_and_active_low(elf: Path) -> None:
    """All colours start off; a lit colour is its pad driven low."""
    m = sil.Machine(elf)
    try:
        for led in sil.LEDS.values():
            assert m.h.sample(led)["led"] == "off", led
        m.advance(3 * sil.MS)        # past the first release of every task
        for colour, led in sil.LEDS.items():
            assert m.h.sample(led)["led"] == "on", colour
        net = {"red": "pad:PC11", "green": "pad:PC12", "blue": "pad:PC13"}
        for colour, pad in net.items():
            got = m.h.sample(pad)
            assert got["value"] == "low", (colour, got)
            assert got.get("direction") == "out", (colour, got)
    finally:
        m.close()


def test_first_edge_is_on(nominal: sil.Run) -> None:
    """The first change of every colour turns it on: it was off."""
    for colour, edges in nominal.led_edges.items():
        assert edges and edges[0][1] == "on", colour


def test_led_phases_aligned(nominal: sil.Run, window: Window) -> None:
    """The three colours release on the same ticks: every red edge has a
    green and a blue edge within 1 ms (they mix in step)."""
    red = [e[0] for e in edges_in(nominal, window, "red")]
    for other in ("green", "blue"):
        times = [e[0] for e in edges_in(nominal, window, other)]
        for t in red:
            assert min(abs(t - x) for x in times) <= JITTER_NS, (other, t)
