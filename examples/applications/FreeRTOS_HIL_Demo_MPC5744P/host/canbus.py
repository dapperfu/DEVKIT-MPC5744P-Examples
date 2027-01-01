"""A CAN bus for the tests: Linux SocketCAN, standard library only."""
import select
import socket
import struct
import threading
import time

FRAME = struct.Struct("=IB3x8s")
TSTAMP = struct.Struct("@ll")
SO_TIMESTAMP = getattr(socket, "SO_TIMESTAMP", 29)     # Linux, not named by Python


class Bus:
    """What the tests need of a CAN bus and its clock.

    A subclass has send(can_id, data), now() in seconds and
    wait(done, timeout), which lets time pass until done() is true. So the
    same tests run in real time on the board and in virtual time on e200-rs.
    """

    def __init__(self):
        self.listeners = []

    def add_listener(self, fn):
        """fn(time, id, data) for every frame"""
        self.listeners.append(fn)

    def remove_listener(self, fn):
        self.listeners.remove(fn)

    def sleep(self, seconds):
        self.wait(lambda: False, seconds)

    def collect(self, ids, done, timeout):
        """Frames with one of these ids until done(frames) or the timeout."""
        frames = []

        def fn(when, can_id, data):
            if can_id in ids:
                frames.append((when, can_id, data))
        self.add_listener(fn)
        try:
            self.wait(lambda: done(frames), timeout)
            return list(frames)
        finally:
            self.remove_listener(fn)

    def request(self, can_id, data, answer_bus, answer_id, match, timeout):
        """Send, and wait for the answer; (round trip in s, data) or None."""
        got = []

        def fn(when, rx_id, rx):
            if rx_id == answer_id and match(rx):
                got.append((when, rx))
        answer_bus.add_listener(fn)
        try:
            t0 = self.now()
            self.send(can_id, data)
            answer_bus.wait(lambda: got, timeout)
            return (got[0][0] - t0, got[0][1]) if got else None
        finally:
            answer_bus.remove_listener(fn)


class CanBus(Bus):
    """Linux SocketCAN. Receives in a thread, so that no frame is lost while a
    test computes."""

    def __init__(self, name):
        super().__init__()
        self.name = name
        self.sock = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
        self.sock.setsockopt(socket.SOL_SOCKET, SO_TIMESTAMP, 1)
        self.sock.bind((name,))
        self.cond = threading.Condition()
        self.stop = False
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    def now(self):
        return time.time()              # the clock of the time stamps

    def wait(self, done, timeout):
        with self.cond:
            return bool(self.cond.wait_for(done, timeout))

    def _run(self):
        while not self.stop:
            if not select.select([self.sock], [], [], 0.1)[0]:
                continue
            try:
                raw, anc, _flags, _addr = self.sock.recvmsg(16, 64)
            except OSError:
                return
            when = time.time()
            for level, kind, data in anc:
                if level == socket.SOL_SOCKET and kind == SO_TIMESTAMP:
                    sec, usec = TSTAMP.unpack(data[:TSTAMP.size])
                    when = sec + usec * 1e-6
            can_id, dlc, data = FRAME.unpack(raw)
            if can_id & 0xE0000000:     # extended, remote or error frame
                continue
            with self.cond:
                for fn in list(self.listeners):
                    fn(when, can_id, data[:dlc])
                self.cond.notify_all()

    def send(self, can_id, data):
        frame = FRAME.pack(can_id, len(data), bytes(data).ljust(8, b"\0"))
        while True:
            try:
                self.sock.send(frame)
                return
            except OSError as e:
                if e.errno != 105:      # ENOBUFS: the interface queue is full
                    raise
                time.sleep(0.001)

    def close(self):
        self.stop = True
        self.thread.join(1)
        self.sock.close()
