"""Host tests for the shared jitter pipeline.

Verifies: SQ-ANA-001
"""

from __future__ import annotations

from analysis.jitter import (
    Edge,
    channel_report,
    cycle_to_cycle_ns,
    mean_frequency_hz,
    peak_to_peak_ns,
    period_jitter_ns,
    periods_ns,
    rising_times,
)


def _ideal(channel: str, period_ns: int, n: int) -> list[Edge]:
    edges: list[Edge] = []
    t = 0
    high = period_ns // 2
    for _ in range(n):
        edges.append(Edge(t_ns=t, channel=channel, level=1))
        edges.append(Edge(t_ns=t + high, channel=channel, level=0))
        t += period_ns
    return edges


def test_ideal_4mhz_zero_jitter() -> None:
    edges = _ideal("PWM01", 250, 16)
    rises = rising_times(edges, "PWM01")
    periods = periods_ns(rises)
    assert periods == [250.0] * (len(rises) - 1)
    jit = period_jitter_ns(periods, 250.0)
    assert peak_to_peak_ns(jit) == 0.0
    assert abs(mean_frequency_hz(rises) - 4_000_000.0) < 1e-6


def test_injected_jitter_peak_to_peak() -> None:
    edges = [
        Edge(0, "G", 1),
        Edge(500, "G", 0),
        Edge(1000, "G", 1),
        Edge(1500, "G", 0),
        Edge(2100, "G", 1),  # period 1100 instead of 1000
        Edge(2600, "G", 0),
        Edge(3000, "G", 1),  # period 900
    ]
    rises = rising_times(edges, "G")
    periods = periods_ns(rises)
    jit = period_jitter_ns(periods, 1000.0)
    assert peak_to_peak_ns(jit) == 200.0
    c2c = cycle_to_cycle_ns(periods)
    assert c2c[0] == 100.0


def test_channel_report_keys() -> None:
    edges = _ideal("PWM01", 250, 8)
    rep = channel_report(edges, "PWM01", 4_000_000.0, 0.5)
    assert rep["rising_edges"] == 8
    assert rep["peak_to_peak_jitter_ns"] == 0.0
