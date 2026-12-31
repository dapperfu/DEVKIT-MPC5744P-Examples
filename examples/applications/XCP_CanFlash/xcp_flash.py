#!/usr/bin/env python3
"""Program an application into the DEVKIT-MPC5744P over CAN, with XCP.

The board needs the bootloader of this example (XCP_CanFlash_Boot). It does
not matter whether the bootloader or an application with XCP is running. Any
example of this repository can be the new application:

  ./xcp_flash.py --can can0 XCP_CanFlash.hex

Uses only the standard library and SocketCAN (Linux). The steps are those of
any XCP flash tool: CONNECT, PROGRAM_START, GET_SECTOR_INFO, PROGRAM_CLEAR,
PROGRAM with PROGRAM_NEXT, BUILD_CHECKSUM, PROGRAM_VERIFY, PROGRAM_RESET.
"""
import argparse
import socket
import struct
import sys
import time
import zlib

ERRORS = {
    0x00: "command processor synchronized", 0x20: "unknown command",
    0x21: "syntax error", 0x22: "out of range", 0x24: "access denied",
    0x27: "mode not valid", 0x29: "sequence error",
    0x31: "the flash reports a failure",
    0x32: "the image has no valid boot header",
}


class XcpError(Exception):
    pass


class SocketCan:
    """The CAN side: send(data), recv(seconds) -> data or None."""

    def __init__(self, interface, tx_id, rx_id):
        self.tx_id = tx_id
        self.sock = socket.socket(socket.AF_CAN, socket.SOCK_RAW,
                                  socket.CAN_RAW)
        self.sock.setsockopt(socket.SOL_CAN_RAW, socket.CAN_RAW_FILTER,
                             struct.pack("=II", rx_id, 0xDFFFFFFF))
        self.sock.bind((interface,))

    def send(self, data):
        frame = struct.pack("=IB3x8s", self.tx_id, len(data), data)
        while True:
            try:
                self.sock.send(frame)
                return
            except OSError as error:
                if error.errno != 105:      # ENOBUFS: the queue is full
                    raise
                time.sleep(0.001)

    def recv(self, timeout):
        self.sock.settimeout(max(timeout, 0.001))
        try:
            frame = self.sock.recv(16)
        except socket.timeout:
            return None
        return frame[8:8 + frame[4]]


class Flasher:
    def __init__(self, bus, timeout=2.0):
        self.bus = bus
        self.timeout = timeout
        self.max_bs = 1

    def answer(self, name, timeout=None):
        while True:
            res = self.bus.recv(timeout or self.timeout)
            if res is None:
                raise XcpError("%s: no answer" % name)
            if res[0] == 0xFD:              # event. 5: still working
                continue
            if res[0] == 0xFE:
                raise XcpError("%s: %s" % (name, ERRORS.get(
                    res[1], "error 0x%02X" % res[1])))
            if res[0] == 0xFF:
                return res

    def command(self, name, *data, timeout=None):
        self.bus.send(bytes(data))
        return self.answer(name, timeout)

    def connect(self, attempts=20):
        for left in reversed(range(attempts)):
            try:
                res = self.command("CONNECT", 0xFF, 0x00, timeout=0.25)
                break
            except XcpError:
                if left == 0:
                    raise
        if not res[1] & 0x10:
            raise XcpError("this program offers no flash programming: is the "
                           "bootloader in flash? (hold SW1 during a reset to "
                           "start it)")
        return res

    def program_start(self):
        res = self.command("PROGRAM_START", 0xD2)
        # Bytes in one block: what the frames hold, and PROGRAM's byte count
        self.max_bs = res[4] if res[2] & 1 else 1

    def sectors(self):
        count = self.command("GET_PGM_PROCESSOR_INFO", 0xCE)[2]
        found = []
        for i in range(count):
            start, size = (struct.unpack(">I", self.command(
                "GET_SECTOR_INFO", 0xCD, mode, i)[4:8])[0] for mode in (0, 1))
            found.append((start, size))
        return found

    def set_mta(self, addr):
        self.command("SET_MTA", 0xF6, 0, 0, 0, *struct.pack(">I", addr))

    def clear(self, addr, size):
        self.set_mta(addr)
        self.command("PROGRAM_CLEAR", 0xD1, 0, 0, 0, *struct.pack(">I", size))

    def program(self, addr, data, progress=lambda n: None):
        self.set_mta(addr)
        block = min(255, 6 * self.max_bs)
        for at in range(0, len(data), block):
            part = data[at:at + block]
            for i in range(0, len(part), 6):
                self.bus.send(bytes([0xCA if i else 0xD0, len(part) - i]) +
                              part[i:i + 6])
            self.answer("PROGRAM at 0x%08X" % (addr + at))
            progress(len(part))
        self.command("PROGRAM", 0xD0, 0)    # end of the segment

    def checksum(self, addr, size):
        self.set_mta(addr)
        res = self.command("BUILD_CHECKSUM", 0xF3, 0, 0, 0,
                           *struct.pack(">I", size))
        if res[1] != 0x09:
            raise XcpError("BUILD_CHECKSUM: not a CRC-32")
        return struct.unpack(">I", res[4:8])[0]


def read_hex(path):
    """The segments of an Intel HEX file: sorted [(address, bytes)]."""
    memory = {}
    base = 0
    ended = False
    with open(path, encoding="ascii") as file:
        for number, line in enumerate(file, 1):
            line = line.strip()
            if not line:
                continue
            try:
                record = bytes.fromhex(line[1:])
                size, offset, kind = struct.unpack(">BHB", record[:4])
                good = (line[0] == ":" and len(record) == size + 5 and
                        sum(record) & 0xFF == 0)
            except (ValueError, struct.error):
                good = False
            if not good:
                raise XcpError("%s:%d: not an Intel HEX record" %
                               (path, number))
            data = record[4:-1]
            if kind == 0:
                for i, byte in enumerate(data):
                    memory[base + offset + i] = byte
            elif kind == 1:
                ended = True
                break
            elif kind == 2:
                base = int.from_bytes(data, "big") << 4
            elif kind == 4:
                base = int.from_bytes(data, "big") << 16
    if not ended:
        raise XcpError("%s: the file is cut off" % path)
    segments = []
    for addr in sorted(memory):
        if segments and segments[-1][0] + len(segments[-1][1]) == addr:
            segments[-1][1].append(memory[addr])
        else:
            segments.append((addr, bytearray([memory[addr]])))
    return [(addr, bytes(data)) for addr, data in segments]


def flash(bus, path, log=print, timeout=2.0):
    """Program the HEX file and start it. Raises XcpError."""
    segments = read_hex(path)
    total = sum(len(data) for _, data in segments)
    xcp = Flasher(bus, timeout)

    xcp.connect()
    log("Connected")
    xcp.program_start()

    used = []
    sectors = xcp.sectors()
    for addr, data in segments:
        inside = [s for s in sectors
                  if addr < s[0] + s[1] and s[0] < addr + len(data)]
        covered = sum(min(addr + len(data), start + size) - max(addr, start)
                      for start, size in inside)
        if covered != len(data):
            raise XcpError("0x%08X-0x%08X is not application flash" %
                           (addr, addr + len(data) - 1))
        used += [s for s in inside if s not in used]

    for start, size in used:
        log("Erase   0x%08X %4d KB" % (start, size // 1024))
        xcp.clear(start, size)
    done = 0

    def progress(count):
        nonlocal done
        if (done + count) * 10 // total != done * 10 // total:
            log("Program %3d %%" % ((done + count) * 100 // total))
        done += count

    for addr, data in segments:
        xcp.program(addr, data, progress)
    for addr, data in segments:
        if xcp.checksum(addr, len(data)) != zlib.crc32(data):
            raise XcpError("verify: 0x%08X-0x%08X differs" %
                           (addr, addr + len(data) - 1))
    xcp.command("PROGRAM_VERIFY", 0xC8, 0, 0, 0, 0, 0, 0, 0)
    log("Verified %d bytes" % total)
    xcp.command("PROGRAM_RESET", 0xCF)
    log("Started the application")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("hex", help="Intel HEX file of the application")
    parser.add_argument("--can", default="can0", metavar="INTERFACE",
                        help="SocketCAN interface, 500 kbit/s (default can0)")
    parser.add_argument("--tx-id", type=lambda s: int(s, 0), default=0x7E0,
                        help="identifier to the board (default 0x7E0)")
    parser.add_argument("--rx-id", type=lambda s: int(s, 0), default=0x7E1,
                        help="identifier from the board (default 0x7E1)")
    args = parser.parse_args()
    try:
        flash(SocketCan(args.can, args.tx_id, args.rx_id), args.hex)
    except (OSError, XcpError) as error:
        sys.exit("xcp_flash: %s" % error)


if __name__ == "__main__":
    main()
