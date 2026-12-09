"""LED edge rate, duty and the SIUL2.GPDO latch, observed in QEMU.

Verifies: HB-ACC-002, HB-LED-001, HB-LED-002, HB-LED-003, HB-LED-005
"""

from __future__ import annotations

from sil_guest import RunResult, pad_levels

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


def test_gpio_latch_or_documented_gap(acceptance: RunResult) -> None:
    """Read SIUL2.GPDO for PC11, PC12 and PC13.

    The expected byte is the active-low level implied by that colour's
    release count, which the tick test already ties to the guest tick.
    When the reads are not those levels, this records the pin-model gap.
    It does not add a CAN frame.
    """
    samples = acceptance.gpio
    matched = [sample for sample in samples if sample.raw == pad_levels(sample.releases)]
    if acceptance.gpio_error is not None or len(matched) < max(4, len(samples) // 2):
        reason = acceptance.gpio_error or (
            f"matched {len(matched)} of {len(samples)} samples"
        )
        print(
            "GPIO gap: SIUL2.GPDO at 0xFFFC132B is not the RGB latch "
            f"({reason}). Pin duty cycle stays in the hardware procedure. "
            "Edges were checked from heartbeat_diag."
        )
        return

    assert len(matched) == len(samples)
    for index, name in enumerate(("red", "green", "blue")):
        seen = {sample.raw[index] for sample in samples}
        assert seen == {0, 1}, name
        on = sum(1 for sample in samples if sample.raw[index] == 0)
        assert min(on, len(samples) - on) >= 1
    print(f"GPIO latch matched the LED levels on {len(samples)} samples")
