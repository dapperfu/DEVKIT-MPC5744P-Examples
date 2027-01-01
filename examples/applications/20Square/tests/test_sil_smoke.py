"""The twenty waves and the smoke test LEDs at the pins, on e200-rs.

Runs the unchanged image in mode A, stage 0, with the potentiometer at 1229
of 4095. ``tests/e200_board.py`` of this repository starts ``e200-sim``, the
emulator of the board, from PATH or E200_SIM. Times are virtual.

Verifies: SQ-SYS-001, SQ-PWM-001, SQ-PWM-002, SQ-PWM-005, SQ-GPIO-001,
SQ-SIL-001
"""

from __future__ import annotations

import os
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parents[2] / "tests"))
from e200_board import Board, find_sim  # noqa: E402

US = 10**6                # in ps, the time unit of the emulator
MS = 10**9
MOTC_PS = 6250            # one count of MOTC_CLK, 160 MHz
POT = 1229                # blue: 3 ms of every 10 ms

# reference/pinmux.md: pad and period in MOTC counts
PWM = {
    "PWM01": ("PD10", 40), "PWM02": ("PD11", 40),
    "PWM03": ("PF0", 80), "PWM04": ("PD14", 80),
    "PWM05": ("PG3", 160), "PWM06": ("PG4", 160),
    "PWM07": ("PG6", 320), "PWM08": ("PA9", 320),
    "PWM09": ("PC14", 640), "PWM10": ("PE14", 1280),
}
# GPIO10 first: bit 0 of the counter, 512 Hz, then half the rate each
GPIO = ["PE13", "PA8", "PB6", "PF3", "PA1", "PA0", "PF7", "PF6", "PF5", "PF4"]


@pytest.fixture(scope="module")
def board() -> Board:
    """The board after 200 ms, when everything is started.

    Returns
    -------
    Board
        It runs on in the tests, in the order of this file.
    """
    if find_sim() is None:
        pytest.skip("e200-sim is not in PATH, and E200_SIM is not set")
    elf = os.environ.get("SQ_ELF", "")
    if not elf or not Path(elf).exists():
        pytest.skip(f"SQ_ELF not found: {elf!r} (run through make sil-test)")
    started = Board(elf, step=10 * MS)
    started.pot(POT)
    started.run(200 * MS)
    return started


def test_pwm_periods(board: Board) -> None:
    """Every period of the ten FlexPWM outputs in 1 ms is exact."""
    board.step = 100 * US
    board.watch(*(pad for pad, _ in PWM.values()))
    board.run(MS)
    board.unwatch(*(pad for pad, _ in PWM.values()))
    for name, (pad, counts) in PWM.items():
        rises = [t for t, level in board.edges.pop(pad) if level == "high"]
        periods = {b - a for a, b in zip(rises, rises[1:])}
        assert periods == {counts * MOTC_PS}, name
        assert abs(len(rises) - MS / (counts * MOTC_PS)) <= 1, name


def test_gpio_counter_and_leds(board: Board) -> None:
    """The GPIOs count in binary, red beats and blue follows the pot.

    One run of 1.1 s: the slowest GPIO and the heartbeat take a second.
    """
    board.step = 10 * MS
    board.watch(*GPIO, "LED_RED", "LED_BLUE")
    board.run(1100 * MS)
    board.close()
    for bit, pad in enumerate(GPIO):
        half = 1e12 / 1024 * 2**bit
        times = [t for t, _ in board.edges[pad]]
        gaps = [b - a for a, b in zip(times, times[1:])]
        assert abs(len(times) - 1100 * MS / half) <= 1, pad
        assert all(abs(g - half) <= 10 * US for g in gaps), (pad, min(gaps), max(gaps))
        if bit:             # it changes when the bit below it falls
            falls = [t for t, level in board.edges[GPIO[bit - 1]] if level == "low"]
            assert all(min(abs(t - f) for f in falls) <= 10 * US for t in times), pad
    red = board.led_edges("LED_RED")
    pulses = [b[0] - a[0] for a, b in zip(red, red[1:]) if a[1] == "on"]
    assert len(pulses) >= 2
    assert all(abs(p - 70 * MS) <= 1 * MS for p in pulses), pulses
    blue = board.led_edges("LED_BLUE")
    pulses = [b[0] - a[0] for a, b in zip(blue, blue[1:]) if a[1] == "on"]
    assert len(pulses) >= 100
    assert all(abs(p - 3 * MS) <= 100 * US for p in pulses[1:]), (min(pulses), max(pulses))
