"""XCP master on CAN for this board: polling, calibration and DAQ lists.

Small on purpose, and with the standard library only. Any other master (pyXCP,
CANape) works with the same A2L file.
"""
import queue
import struct
import time

import a2l

CRO, DTO = 0x7E0, 0x7E1
EVENTS = {1: 0, 2: 1, 5: 2, 10: 3, 20: 4, 50: 5, 100: 6, 250: 7, 500: 8, 1000: 9}


class XcpError(Exception):
    def __init__(self, cmd, code):
        super().__init__("command 0x%02X: error 0x%02X" % (cmd, code))
        self.code = code


class Xcp:
    def __init__(self, bus, a2l_path, timeout=2.0):
        self.bus = bus
        self.timeout = timeout
        self.sym = a2l.load(a2l_path)
        self.answers = queue.Queue()
        self.daq_fn = None
        bus.add_listener(self._rx)

    def _rx(self, when, can_id, data):
        if can_id != DTO or not data:
            return
        if data[0] >= 0xFC:
            self.answers.put(data)
        elif self.daq_fn:
            self.daq_fn(when, data)

    def command(self, *data, timeout=None):
        while not self.answers.empty():
            self.answers.get_nowait()
        self.bus.send(CRO, bytes(data))
        end = time.monotonic() + (timeout or self.timeout)
        while True:
            try:
                r = self.answers.get(timeout=max(0.0, end - time.monotonic()))
            except queue.Empty:
                raise TimeoutError("XCP: no answer to 0x%02X" % data[0]) from None
            if r[0] == 0xFF:
                return r
            if r[0] == 0xFE:
                raise XcpError(data[0], r[1])

    def connect(self, tries=30):
        for i in range(tries):
            try:
                return self.command(0xFF, 0, timeout=1.0)    # the board may still boot
            except TimeoutError:
                if i == tries - 1:
                    raise

    def disconnect(self):
        return self.command(0xFE)

    def upload(self, address, n):
        if n <= 7:
            return self.command(0xF4, n, 0, 0, *struct.pack(">I", address))[1:1 + n]
        self.command(0xF6, 0, 0, 0, *struct.pack(">I", address))
        out = b""
        while len(out) < n:
            k = min(7, n - len(out))
            out += self.command(0xF5, k)[1:1 + k]
        return out

    def download(self, address, data):
        self.command(0xF6, 0, 0, 0, *struct.pack(">I", address))
        for i in range(0, len(data), 4):        # 4: whole elements, aligned
            part = data[i:i + 4]
            self.command(0xF0, len(part), *part)

    def read(self, name):
        s = self.sym[name]
        v = struct.unpack(">%d%s" % (s.count, s.fmt), self.upload(s.address, a2l.size(s)))
        return v[0] if s.count == 1 else list(v)

    def write(self, name, value, index=None):
        s = self.sym[name]
        if not s.writable:
            raise ValueError("%s is a measurement" % name)
        if index is not None:
            self.download(s.address + index * struct.calcsize(">" + s.fmt),
                          struct.pack(">" + s.fmt, value))
            return
        vals = value if isinstance(value, (list, tuple)) else [value] * s.count
        self.download(s.address, struct.pack(">%d%s" % (s.count, s.fmt), *vals))

    def daq_setup(self, names, period_ms):
        """One DAQ list. A name is a variable or (array, index)."""
        entries = []
        for n in names:
            name, i = n if isinstance(n, tuple) else (n, 0)
            s = self.sym[name]
            k = struct.calcsize(">" + s.fmt)
            entries.append((s.address + i * k, k, s.fmt))
        odts = [[]]
        for e in entries:
            if sum(x[1] for x in odts[-1]) + e[1] > 7:
                odts.append([])
            odts[-1].append(e)
        self.command(0xD6)
        self.command(0xD5, 0, 0, 1)
        self.command(0xD4, 0, 0, 0, len(odts))
        for o, es in enumerate(odts):
            self.command(0xD3, 0, 0, 0, o, len(es))
        for o, es in enumerate(odts):
            self.command(0xE2, 0, 0, 0, o, 0)
            for addr, k, _ in es:
                self.command(0xE1, 0xFF, k, 0, *struct.pack(">I", addr))
        self.command(0xE0, 0, 0, 0, 0, EVENTS[period_ms], 1, 0)
        return odts

    def daq_start(self, odts, fn):
        """fn(values) for every complete sample"""
        state = {"next": 0, "vals": []}

        def rx(_when, data):
            pid = data[0]
            if pid != state["next"] or pid >= len(odts):
                state["next"], state["vals"] = 0, []
                if pid != 0:
                    return
            pos = 1
            for _, k, f in odts[pid]:
                state["vals"].append(struct.unpack_from(">" + f, data, pos)[0])
                pos += k
            state["next"] = pid + 1
            if state["next"] == len(odts):
                vals, state["next"], state["vals"] = state["vals"], 0, []
                fn(vals)
        self.daq_fn = rx
        self.command(0xDE, 1, 0, 0)

    def daq_stop(self):
        self.command(0xDD, 0)
        self.daq_fn = None
