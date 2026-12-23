"""QEMU test of examples/applications/XCP: ECM1 and ECM2 in two QEMU instances
on one CAN bus, measured and calibrated over XCP with pyxcp.

    tests/.venv/bin/pytest tests/test_xcp_ecm.py

Needs the e200 QEMU fork and a vcan interface (see xcp_ecm.py). One 10 s DAQ
of both ECMs, after calibrating each, is shared by the measurement checks.
"""

from __future__ import annotations

import math
import shutil
from pathlib import Path

import pytest

from xcp_ecm import CAN_IF, ECMS, QEMU, SIGNAL_PERIOD_S, QemuPair, measure

DURATION_S = 10.0

pytestmark = pytest.mark.skipif(
    not (shutil.which(QEMU) or Path(QEMU).exists()) or not Path(f"/sys/class/net/{CAN_IF}").exists(),
    reason=f"needs {QEMU} and the CAN interface {CAN_IF}",
)

# Calibration written before the measurement
CAL = {
    "ECM1": {"sineAmplitude": 2.0, "sineFrequency": 1.0, "sineOffset": 0.5},
    "ECM2": {"squareAmplitude": 1.5, "squareFrequency": 0.5, "squareOffset": -0.5, "squareDutyCycle": 25.0},
}


@pytest.fixture(scope="module")
def ecms():
    with QemuPair() as pair, pair.session("ECM1") as ecm1, pair.session("ECM2") as ecm2:
        yield {"ECM1": ecm1, "ECM2": ecm2}


@pytest.fixture(scope="module")
def data(ecms):
    for name, values in CAL.items():
        for param, value in values.items():
            ecms[name].download(param, value)
    return measure(list(ecms.values()), DURATION_S)


@pytest.mark.parametrize("name", ECMS)
def test_connect(ecms, name):
    s = ecms[name]
    assert s.station_id == name
    assert s.master.slaveProperties.maxCto == 8
    assert s.master.slaveProperties.byteOrder == "MOTOROLA" or str(s.master.slaveProperties.byteOrder).endswith("MOTOROLA")


def test_defaults(ecms):
    # Before the calibration fixture runs (tests run in file order)
    assert ecms["ECM1"].parameters() == {"sineAmplitude": 1.0, "sineFrequency": 0.5, "sineOffset": 0.0}
    assert ecms["ECM2"].parameters() == {
        "squareAmplitude": 1.0, "squareFrequency": 0.5, "squareOffset": 0.0, "squareDutyCycle": 50.0}


@pytest.mark.parametrize("name", ECMS)
def test_calibration_read_back(data, name):
    assert data[name].parameters == pytest.approx(CAL[name])


@pytest.mark.parametrize("name", ECMS)
def test_sample_rate(data, name):
    m = data[name]
    expected = DURATION_S / SIGNAL_PERIOD_S
    assert 0.8 * expected <= len(m.t) <= 1.2 * expected
    steps = [b - a for a, b in zip(m.t, m.t[1:])]
    assert sum(steps) / len(steps) == pytest.approx(SIGNAL_PERIOD_S, rel=0.05)


def test_sine(data):
    m, cal = data["ECM1"], CAL["ECM1"]
    for v, p in zip(m.signal, m.phase):
        assert v == pytest.approx(cal["sineOffset"] + cal["sineAmplitude"] * math.sin(2 * math.pi * p), abs=1e-3)
    assert max(m.signal) == pytest.approx(cal["sineOffset"] + cal["sineAmplitude"], abs=0.05)
    assert min(m.signal) == pytest.approx(cal["sineOffset"] - cal["sineAmplitude"], abs=0.05)
    # 1 Hz at 50 ms: the phase steps by 0.05
    steps = [(b - a) % 1.0 for a, b in zip(m.phase, m.phase[1:])]
    assert sum(steps) / len(steps) == pytest.approx(cal["sineFrequency"] * SIGNAL_PERIOD_S, rel=0.05)


def test_square(data):
    m, cal = data["ECM2"], CAL["ECM2"]
    high = cal["squareOffset"] + cal["squareAmplitude"]
    low = cal["squareOffset"] - cal["squareAmplitude"]
    for v, p in zip(m.signal, m.phase):
        assert v == pytest.approx(high if p * 100.0 < cal["squareDutyCycle"] else low)
    duty = sum(v == pytest.approx(high) for v in m.signal) / len(m.signal)
    assert duty == pytest.approx(cal["squareDutyCycle"] / 100.0, abs=0.05)
