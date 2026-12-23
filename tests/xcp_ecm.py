"""Run ECM1 and ECM2 of examples/applications/XCP in two QEMU instances on one
CAN bus, and measure and calibrate them over XCP with pyxcp.

Used by ``test_xcp_ecm.py`` (pytest) and by the notebooks
``xcp_ecm1_sine.ipynb`` and ``xcp_ecm2_square.ipynb``.

Both QEMU instances join one SocketCAN interface (``vcan0`` by default, or
``XCP_QEMU_CAN_IF``). Create it once, as root::

    ip link add vcan0 type vcan && ip link set vcan0 up

The QEMU binary is the e200 fork (``XCP_QEMU``, default
``/opt/e200-toolchain/bin/qemu-system-ppc``). The ELF and A2L files are the
committed ones in each ECM directory, or those of ``XCP_ELF_DIR`` (for
example ``examples/applications/XCP/build``) when it is set.

Example::

    with QemuPair() as pair, pair.session("ECM1") as ecm1, pair.session("ECM2") as ecm2:
        ecm1.download("sineFrequency", 1.0)
        data = measure([ecm1, ecm2], 10.0)
"""

from __future__ import annotations

import logging
import os
import re
import struct
import subprocess
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path

from pyxcp import Master
from pyxcp.config import create_application_from_config
from pyxcp.daq_stim import DaqList, DaqOnlinePolicy

REPO = Path(__file__).resolve().parent.parent
XCP_DIR = REPO / "examples" / "applications" / "XCP"

logging.getLogger("pyxcp").setLevel(logging.ERROR)

QEMU = os.environ.get("XCP_QEMU", "/opt/e200-toolchain/bin/qemu-system-ppc")
CAN_IF = os.environ.get("XCP_QEMU_CAN_IF", "vcan0")
BOOT_S = 1.5  # QEMU start-up until the XCP task answers


@dataclass(frozen=True)
class Ecm:
    """One XCP server of examples/applications/XCP."""

    name: str
    can_id_master: int  # client to board
    can_id_slave: int  # board to client
    signal: str  # the measured wave
    phase: str
    parameters: tuple[str, ...]  # calibration objects

    def file(self, suffix: str) -> Path:
        base = Path(os.environ["XCP_ELF_DIR"]) if "XCP_ELF_DIR" in os.environ else XCP_DIR / self.name
        return base / f"{self.name}{suffix}"


ECMS = {
    "ECM1": Ecm("ECM1", 0x7E0, 0x7E1, "sineSignal", "sinePhase",
                ("sineAmplitude", "sineFrequency", "sineOffset")),
    "ECM2": Ecm("ECM2", 0x7E2, 0x7E3, "squareSignal", "squarePhase",
                ("squareAmplitude", "squareFrequency", "squareOffset", "squareDutyCycle")),
}

SIGNAL_PERIOD_S = 0.050  # the "50ms" event, event channel 0


def a2l_addresses(path: Path) -> dict[str, int]:
    """Addresses of the MEASUREMENT and CHARACTERISTIC objects of an A2L file."""
    text = path.read_text()
    addresses = {}
    for m in re.finditer(r"/begin MEASUREMENT (\w+).*?ECU_ADDRESS (0x[0-9A-Fa-f]+)", text, re.S):
        addresses[m.group(1)] = int(m.group(2), 16)
    for m in re.finditer(r"/begin CHARACTERISTIC (\w+) \"[^\"]*\" VALUE (0x[0-9A-Fa-f]+)", text):
        addresses[m.group(1)] = int(m.group(2), 16)
    return addresses


class _Collector(DaqOnlinePolicy):
    """DAQ policy that keeps every sample: (timestamp s, signal, phase)."""

    def __init__(self, daq_lists):
        super().__init__(daq_lists)
        self.samples: list[tuple[float, float, float]] = []
        self.lock = threading.Lock()

    def on_daq_list(self, daq_list: int, timestamp0: int, timestamp1: int, payload: list):
        # timestamp1: the DAQ timestamp of the ECM, which pyxcp gives in ns
        with self.lock:
            self.samples.append((timestamp1 * 1e-9, float(payload[0]), float(payload[1])))


class Session:
    """A connected pyxcp master for one ECM."""

    def __init__(self, ecm: Ecm, channel: str = CAN_IF):
        self.ecm = ecm
        self.addresses = a2l_addresses(ecm.file(".a2l"))
        app = create_application_from_config({"Transport": {"CAN": {
            "interface": "socketcan",
            "channel": channel,
            "can_id_master": ecm.can_id_master,
            "can_id_slave": ecm.can_id_slave,
        }}}, log_level=logging.WARNING)
        daq = DaqList(
            name=f"{ecm.name}_daq",
            event_num=0,
            stim=False,
            enable_timestamps=True,
            measurements=[
                (ecm.signal, self.addresses[ecm.signal], 0, "F32"),
                (ecm.phase, self.addresses[ecm.phase], 0, "F32"),
            ],
            priority=0,
            prescaler=1,
        )
        self.collector = _Collector([daq])
        self.master = Master("can", config=app, policy=self.collector)
        self.master.__enter__()
        self.connect_response = self.master.connect()
        self.station_id = self.master.identifier(1)

    def __enter__(self) -> "Session":
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        if self.master is None:
            return
        try:
            self.master.disconnect()
        finally:
            self.master.__exit__(None, None, None)
            self.master = None

    # Calibration and polling (SHORT_UPLOAD / DOWNLOAD of float32, big endian)
    def upload(self, name: str) -> float:
        return struct.unpack(">f", self.master.shortUpload(4, self.addresses[name]))[0]

    def download(self, name: str, value: float) -> None:
        self.master.setMta(self.addresses[name])
        self.master.download(struct.pack(">f", value))

    def parameters(self) -> dict[str, float]:
        return {name: self.upload(name) for name in self.ecm.parameters}

    # DAQ of the signal and its phase on event "50ms"
    def daq_setup(self):
        self.collector.samples.clear()
        self.collector.setup()

    def daq_start(self):
        self.collector.start()

    def daq_stop(self):
        self.collector.stop()


@dataclass
class Measurement:
    """Samples of one ECM: times relative to the first sample."""

    ecm: Ecm
    parameters: dict[str, float]
    t: list[float] = field(default_factory=list)
    signal: list[float] = field(default_factory=list)
    phase: list[float] = field(default_factory=list)


def measure(sessions: list[Session], duration: float) -> dict[str, Measurement]:
    """DAQ on every session at once for duration seconds (wall clock)."""
    for s in sessions:
        s.daq_setup()
    for s in sessions:
        s.daq_start()
    time.sleep(duration)
    for s in sessions:
        s.daq_stop()

    result = {}
    for s in sessions:
        samples = sorted(s.collector.samples)
        m = Measurement(s.ecm, s.parameters())
        if samples:
            t0 = samples[0][0]
            m.t = [ts - t0 for ts, _, _ in samples]
            m.signal = [v for _, v, _ in samples]
            m.phase = [p for _, _, p in samples]
        result[s.ecm.name] = m
    return result


class QemuPair:
    """ECM1 and ECM2, each in its own QEMU, on one SocketCAN interface."""

    def __init__(self, channel: str = CAN_IF, qemu: str = QEMU):
        self.channel = channel
        self.qemu = qemu
        self.procs: dict[str, subprocess.Popen] = {}

    def __enter__(self) -> "QemuPair":
        if not Path(f"/sys/class/net/{self.channel}").exists():
            raise RuntimeError(f"no CAN interface {self.channel}: "
                               f"ip link add {self.channel} type vcan && ip link set {self.channel} up")
        for name, ecm in ECMS.items():
            self.procs[name] = subprocess.Popen([
                self.qemu, "-M", "devkit-mpc5744p,canbus0=canbus0",
                "-display", "none", "-monitor", "none",
                "-object", "can-bus,id=canbus0",
                "-object", f"can-host-socketcan,id=can0,if={self.channel},canbus=canbus0",
                "-serial", "null", "-serial", "null",
                "-kernel", str(ecm.file(".elf")),
            ])
        time.sleep(BOOT_S)
        for name, proc in self.procs.items():
            if proc.poll() is not None:
                self.__exit__(None, None, None)
                raise RuntimeError(f"QEMU of {name} exited with {proc.returncode}")
        return self

    def __exit__(self, *exc):
        for proc in self.procs.values():
            proc.terminate()
        for proc in self.procs.values():
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
        self.procs.clear()

    def session(self, name: str) -> "Session":
        """A connected Session; use it in a with statement, or close() it."""
        return Session(ECMS[name], self.channel)
