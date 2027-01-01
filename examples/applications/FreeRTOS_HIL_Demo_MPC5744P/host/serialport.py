"""A serial port with the standard library, and the packets on it."""
import os
import select
import termios
import time


def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xFFFF
    return crc


def packet(kind, payload):
    body = bytes([kind, len(payload)]) + bytes(payload)
    return b"\xA5\x5A" + body + crc16(body).to_bytes(2, "big")


class SerialPort:
    """path: a tty. Raw, 8N1."""

    def __init__(self, path, baud=115200):
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        a = termios.tcgetattr(self.fd)
        speed = getattr(termios, "B%d" % baud)
        a[0] = a[1] = a[3] = 0
        a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        a[4] = a[5] = speed
        a[6][termios.VMIN] = a[6][termios.VTIME] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, a)
        termios.tcflush(self.fd, termios.TCIOFLUSH)

    def write(self, data):
        while data:
            select.select([], [self.fd], [], 1)
            data = data[os.write(self.fd, data):]

    def read(self, timeout):
        if select.select([self.fd], [], [], timeout)[0]:
            return os.read(self.fd, 4096)
        return b""

    def now(self):
        return time.monotonic()

    def close(self):
        os.close(self.fd)


def exchange(port, kind, payload, timeout):
    """Send a request; the payload of its answer, or None."""
    port.write(packet(kind, payload))
    end = port.now() + timeout
    buf = b""
    while port.now() < end:
        buf += port.read(0.005)
        i = buf.find(b"\xA5\x5A")
        if i >= 0 and len(buf) >= i + 4 and len(buf) >= i + 6 + buf[i + 3]:
            n = buf[i + 3]
            body, crc = buf[i + 2:i + 4 + n], buf[i + 4 + n:i + 6 + n]
            if crc16(body) != int.from_bytes(crc, "big") or body[0] != kind | 0x80:
                return None
            return body[2:]
    return None
