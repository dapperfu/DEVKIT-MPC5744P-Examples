"""LED edge rate and duty, in the program and at the pins, on e200-rs.

Verifies: HB-ACC-002, HB-LED-001, HB-LED-002, HB-LED-003, HB-LED-005
"""

from __future__ import annotations

from sil_guest import MS, RunResult

PERIODS = {"led_red": 500, "led_green": 250, "led_blue": 125}


def test_led_edges_follow_guest_ticks(acceptance: RunResult) -> None:
    """Each colour toggles once per period, active low, through tick 60000.

    Off is 1 and on is 0. An even release count ends on off because the pad
    starts off and every release toggles it. Equal edges and a one-tick
    phase bound are a 50 percent square wave.
    """
    diag = acceptance.diag
    assert 60000 <= diag.tick < 60010
    for name, period in PERIODS.items():
        task = diag.task(name)
        edges = 60000 // period
        assert task.releases == edges
        assert task.missed == 0
        assert -1 <= task.phase_min_ticks <= task.phase_max_ticks <= 1
        assert task.last_level == (1 if edges % 2 == 0 else 0)
    assert diag.led_red == diag.task("led_red").last_level
    assert diag.led_green == diag.task("led_green").last_level
    assert diag.led_blue == diag.task("led_blue").last_level


def test_led_pins_follow_the_releases(acceptance: RunResult) -> None:
    """The pins of PC11, PC12 and PC13 change once per release.

    The times are those of the emulator, outside the program: every half
    period within one tick, lit first, and 50 percent duty.
    """
    for name, period in PERIODS.items():
        edges = acceptance.edges[name]
        assert len(edges) == acceptance.diag.task(name).releases, name
        assert edges[0][1] == "on", name
        times = [(b - a) / MS for a, b in zip([t for t, _ in edges],
                                              [t for t, _ in edges[1:]])]
        assert all(abs(t - period) <= 1 for t in times), (name, min(times), max(times))
        lit, dark = times[0::2], times[1::2]
        assert abs(sum(lit) / len(lit) - sum(dark) / len(dark)) <= 0.01 * period, name
