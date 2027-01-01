"""The jumper harness of hardware/harness.csv, for the emulated board.

QEMU stops every quantum and tells which nets changed, at which time. A wire
repeats those edges on its other end one quantum later, each at its own time:
the delay is constant, so frequency and duty cycle are exact. An RC filter is
integrated over the same edges and its voltage set once per quantum.

Everything runs in a thread: the tests talk to the board over CAN meanwhile.
"""
import csv
import json
import math
import os
import socket
import threading
import time


LEVEL = {"low": 0, "high": 1}
ADC0_CHANNEL = {"J4-5": 11, "J4-7": 12, "J4-9": 13}


class Qmp:
    def __init__(self, path):
        self.file = connect(path).makefile("rw", encoding="utf-8")
        self.file.readline()
        self._send([dict(execute="qmp_capabilities")])

    def _send(self, commands):
        self.file.write("".join(json.dumps(c) + "\n" for c in commands))
        self.file.flush()
        left = len(commands)
        while left:
            msg = json.loads(self.file.readline())
            if "error" in msg:
                raise RuntimeError("QMP: %s" % msg["error"]["desc"])
            left -= "return" in msg

    def set_inputs(self, values):
        self._send([dict(execute="qom-set", arguments=dict(
            path="/machine/soc/adc_0", property="input[%d]" % ch, value=v)) for ch, v in values])


class Rc:
    def __init__(self, dst, tau_ns, high_mv):
        self.dst, self.tau, self.high = dst, tau_ns, high_mv
        self.v, self.level, self.t, self.sent = 0.0, 0, 0, None

    def advance(self, t):
        goal = self.high if self.level else 0.0
        self.v = goal + (self.v - goal) * math.exp(-(t - self.t) / self.tau)
        self.t = t


class SilHarness(threading.Thread):
    def __init__(self, sil_path, address, netlist, harness_csv, quantum_ns, tau_ms, on_error=None,
                 qmp=None):
        super().__init__(daemon=True)
        import sys
        sys.path.insert(0, sil_path)
        import e200_sil
        end = time.monotonic() + 20
        while not os.path.exists(address) and time.monotonic() < end:
            time.sleep(0.02)
        self.h = e200_sil.Harness(address, timeout=60, connect_timeout=20)
        self.h.sock.settimeout(60)
        ready = self.h.hello(mode="lockstep", quantum_ns=quantum_ns, observe="batch",
                             map_hash=e200_sil.map_hash(netlist))
        self.quantum = quantum_ns
        self.net_of = {c["id"]: c["net"] for c in ready["conns"] if c.get("net")}
        self.wires, self.rcs, self.grounds = {}, {}, []
        with open(harness_csv, newline="", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                if row["kind"] == "wire":
                    self.wires.setdefault(self.net_of[row["from"]], []).append(row["to"])
                elif row["kind"] == "rc":
                    self.rcs.setdefault(self.net_of[row["from"]], []).append(
                        Rc(row["to"], tau_ms * 1e6, 3300.0))
                elif row["kind"] == "ground":
                    self.grounds.append(row["from"])
        # QEMU connects the shared analog pads to ADC_1 only: set ADC_0 too
        self.qmp = Qmp(qmp) if qmp else None
        self.adc0 = []
        self.todo = []
        self.lock = threading.Lock()
        self.now = self.h.sync["t"]
        self.end = False
        self.error = None
        self.edges = {}
        self.on_error = on_error
        for pin in self.grounds:
            self.strap(pin, True)

    def strap(self, pin, closed):
        with self.lock:
            self.todo.append(dict(id=pin, value=0 if closed else None))

    def drive_pot(self, value):
        with self.lock:
            self.todo.append(dict(id="part:RV1", value=value))

    def _step(self):
        h, out = self.h, []
        with self.lock:
            todo, self.todo = self.todo, []

        def send(kind, **f):
            f.update(v=2, seq=h.seq, type=kind)
            h.seq += 1
            out.append(json.dumps(f))
        for d in todo:
            send("DRIVE", **d)
        for t, pin, value in self.pending:
            send("DRIVE", id=pin, value=value, t=max(t, self.now + 1))
        for rcs in self.rcs.values():
            for rc in rcs:
                mv = round(rc.v)
                if rc.sent is None or abs(mv - rc.sent) >= 3:   # 3 mV
                    rc.sent = mv
                    send("DRIVE", id=rc.dst, mode="analog", mv=mv)
                    self.adc0.append((ADC0_CHANNEL[rc.dst], min(4095, mv * 4096 // 3300)))
        send("CONTINUE", ref=h.sync["seq"])
        if self.qmp and self.adc0:
            self.qmp.set_inputs(self.adc0)
            self.adc0 = []
        h.file.write("\n".join(out) + "\n")
        h.file.flush()
        edges = []
        while True:
            msg = json.loads(h.file.readline())
            kind = msg["type"]
            if kind == "EDGE_BATCH":
                edges += msg["edges"]
            elif kind == "SYNC":
                h.sync = msg
                break
            elif kind == "ERROR":
                raise RuntimeError("QEMU: %s: %s" % (msg["code"], msg["message"]))
        self.now = h.sync["t"]
        self.pending = []
        for e in edges:
            net = e.get("net")
            level = LEVEL.get(e["value"])
            if level is None or e.get("cause") == "harness":
                continue
            for pin in self.wires.get(net, ()):
                self.pending.append((e["t"] + self.quantum, pin, level))
                self.edges[pin] = self.edges.get(pin, 0) + 1
            for rc in self.rcs.get(net, ()):
                rc.advance(e["t"])
                rc.level = level
        self.pending.sort(key=lambda p: p[0])
        for rcs in self.rcs.values():
            for rc in rcs:
                rc.advance(self.now)

    def run(self):
        self.pending = []
        try:
            while not self.end:
                self._step()
        except Exception as e:
            if not self.end:
                self.error = e
                if self.on_error:
                    self.on_error(e)

    def close(self):
        self.end = True
        self.join(5)


class Echo(threading.Thread):
    """LINFlexD_1 as a socket: the jumper J3-14 to J3-16"""

    def __init__(self, path):
        super().__init__(daemon=True)
        self.sock = connect(path)

    def run(self):
        while True:
            try:
                data = self.sock.recv(4096)
                if not data:
                    return
                self.sock.sendall(data)
            except OSError:
                return


class SocketPort:
    """A serial port of QEMU, like host/serialport.SerialPort"""

    def __init__(self, path):
        self.sock = connect(path)

    def write(self, data):
        self.sock.sendall(data)

    def read(self, timeout):
        self.sock.settimeout(timeout)
        try:
            return self.sock.recv(4096)
        except (socket.timeout, TimeoutError):
            return b""


def connect(path):
    """A Unix socket that QEMU is about to make"""
    end = time.monotonic() + 20
    while True:
        s = socket.socket(socket.AF_UNIX)
        try:
            s.connect(path)
            return s
        except OSError:
            s.close()
            if time.monotonic() > end:
                raise
            time.sleep(0.05)
