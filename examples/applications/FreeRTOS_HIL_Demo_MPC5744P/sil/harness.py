"""The board and its jumper harness on e200-rs, for the tests of host/.

The wires of hardware/harness.csv become nets of the emulator, so a signal
passes them in no time, and an unconnected wire can be left out. Only the RC
filters are worked out here, from the edges of their PWM signals.

Time moves only while a test waits. The same run gives the same result again,
however busy the computer is.
"""
import csv
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "..", "tests"))

from e200_sil import HIGH, LOW, US, Client, analog

from canbus import Bus

PS = 1e-12
VIO = 3300000.0             # uV
UART_TX, UART_RX = "dut.PB2", "dut.PB3"     # LINFlexD_0, the OpenSDA port


class Rc:
    def __init__(self, source, pin, tau_ms):
        self.source, self.pin, self.tau = source, pin, tau_ms * 1e9
        self.uv, self.high, self.time, self.sent = 0.0, False, 0, None

    def advance(self, time):
        goal = VIO if self.high else 0.0
        self.uv = goal + (self.uv - goal) * math.exp(-(time - self.time) / self.tau)
        self.time = time


class Harness:
    def __init__(self, client, harness_csv, tau_ms, quantum_us, without=()):
        self.client, self.quantum = client, quantum_us * US
        self.time = int(client.ready()["time"])
        self.cans, self.rcs, self.uart = [], [], None
        with open(harness_csv, newline="", encoding="utf-8") as f:
            every = list(csv.DictReader(f))
        rows = [r for r in every if r["id"] not in without]
        # An open ADC pin still has some voltage
        for r in every:
            if r["id"] in without and r["kind"] == "rc":
                client.drive("dut." + r["to"], analog(1000000))
            elif r["id"] in without and r["from"] == "J1-14":
                client.drive("dut.J1-14", analog(round(VIO)))      # its pull-up
        nets = {}
        for r in rows:
            if r["kind"] in ("wire", "uart"):
                nets.setdefault(r["from"], []).append(r["to"])
            elif r["kind"] == "rc":
                self.rcs.append(Rc("dut." + r["from"], "dut." + r["to"], tau_ms))
            elif r["kind"] == "ground":
                self.ground(r["from"], True)
        for a, others in nets.items():
            client.connect("wire_" + a, ["dut." + pin for pin in [a] + others])
        client.drive(UART_RX, HIGH)
        client.capture(UART_TX, *sorted({rc.source for rc in self.rcs}))
        self._filters()

    def ground(self, pin, closed):
        """The strap J1-12, or the ground sense J1-14, which the ADC reads too"""
        if closed:
            self.client.drive("dut." + pin, analog(0) if pin == "J1-14" else LOW)
        else:
            self.client.release("dut." + pin)

    def _filters(self):
        for rc in self.rcs:
            uv = round(rc.uv)
            if rc.sent is None or abs(uv - rc.sent) >= 200:
                rc.sent = uv
                self.client.drive(rc.pin, analog(uv))

    def now(self):
        return self.time * PS

    def advance(self, until):
        run = self.client.run_until(until)
        if run.reason != "time_reached":
            raise RuntimeError("the emulator stopped at %.6f s: %s" % (run.time * PS, run.stop))
        self.time = run.time
        for e in self.client.edges():
            if e.endpoint == UART_TX:
                if self.uart:
                    self.uart.edge(e.time, e.state != "low")
            for rc in self.rcs:
                if rc.source == e.endpoint:
                    rc.advance(e.time)
                    rc.high = e.state == "high"
        if self.client.lost_edges:
            raise RuntimeError("the emulator lost edges: shorten quantum_us")
        for rc in self.rcs:
            rc.advance(self.time)
        self._filters()
        for can in self.cans:
            can.poll()

    def wait(self, done, timeout):
        end = self.time + round(timeout / PS)
        while True:
            if done():
                return True
            if self.time >= end:
                return False
            self.advance(min(end, self.time + self.quantum))


class SimCan(Bus):
    """A CAN network of the emulator, like canbus.CanBus"""

    def __init__(self, harness, network):
        super().__init__()
        self.harness, self.network, self.cursor = harness, network, 0
        self.now, self.wait = harness.now, harness.wait
        harness.cans.append(self)

    def send(self, can_id, data):
        self.harness.client.can_send(self.network, can_id, bytes(data))

    def poll(self):
        frames, self.cursor = self.harness.client.can_receive(self.network, self.cursor)
        if self.harness.client.lost_frames:
            raise RuntimeError("the emulator lost CAN frames: shorten quantum_us")
        for f in frames:
            if not (f.extended or f.remote or f.fd) and f.source.startswith("dut"):
                for fn in list(self.listeners):
                    fn(f.time * PS, f.id, f.data)


class SimPort:
    """The PC's end of the serial port, bit by bit: like serialport.SerialPort"""

    def __init__(self, harness, baud=115200):
        self.harness, self.bit = harness, 1e12 / baud
        self.now = harness.now
        self.free = 0               # the line to the board is free from here on
        self.edges = []             # (time, level) of the line from the board
        self.level = True
        harness.uart = self

    def write(self, data):
        t, points, last = max(self.free, self.harness.time + US), [], True
        for byte in data:
            for bit in [0] + [byte >> i & 1 for i in range(8)] + [1]:
                if bool(bit) != last:
                    last = bool(bit)
                    points.append((round(t), HIGH if last else LOW))
                t += self.bit
        self.free = t
        self.harness.client.wave({UART_RX: points})

    def edge(self, time, level):
        self.edges.append((time, level))

    def _bytes(self):
        """The bytes whose stop bit has passed"""
        out = bytearray()
        while True:
            while self.edges and (self.edges[0][1] or not self.level):
                self.level = self.edges.pop(0)[1]
            if not self.edges or self.edges[0][0] + 9.5 * self.bit > self.harness.time:
                return bytes(out)
            start, level, bits = self.edges[0][0], True, []
            for i in range(10):
                while self.edges and self.edges[0][0] <= start + (i + 0.5) * self.bit:
                    level = self.edges.pop(0)[1]
                bits.append(level)
            self.level = level
            if not bits[0] and bits[9]:
                out.append(sum(b << i for i, b in enumerate(bits[1:9])))

    def read(self, timeout):
        got = []

        def ready():
            data = self._bytes()
            if data:
                got.append(data)
            return got
        self.harness.wait(ready, timeout)
        return b"".join(got)


def connect(path, timeout=900):
    while True:
        try:
            return Client.unix(path, timeout)
        except ConnectionRefusedError:      # made, but it does not listen yet
            time.sleep(0.01)
