#!/usr/bin/env python3
"""Check HeartBeatCAN frames in a candump log or on an already-open SocketCAN interface.

This tool does not configure the interface and does not call sudo. A log
file is any path that exists. Anything else is treated as an interface
name that is already up.
"""

import argparse
import os
import socket
import struct
import sys
import time


MESSAGES = {
    0x100: {"dlc": 1, "period": 1.0, "modulus": 256, "decrement": False},
    0x101: {"dlc": 1, "period": 0.5, "modulus": 256, "decrement": True},
    0x102: {"dlc": 2, "period": 0.1, "modulus": 65536, "decrement": False},
    0x103: {"dlc": 2, "period": 0.05, "modulus": 65536, "decrement": True},
}


def value_of(payload, dlc):
    value = payload[0]
    if dlc == 2:
        value = payload[0] | (payload[1] << 8)
    return value


def parse_log_line(line):
    text = line.strip()
    if text == "" or text.startswith("#"):
        return None
    if text[0] != "(":
        raise ValueError("not a candump log line: %s" % text)
    end = text.find(")")
    if end < 0:
        raise ValueError("missing timestamp: %s" % text)
    stamp = float(text[1:end])
    rest = text[end + 1:].strip().split()
    if len(rest) < 2:
        raise ValueError("missing frame: %s" % text)
    field = rest[-1]
    if "#" not in field:
        raise ValueError("missing payload: %s" % text)
    ident, data = field.split("#", 1)
    if data.startswith("R"):
        raise ValueError("remote frame: %s" % text)
    can_id = int(ident, 16)
    payload = bytes.fromhex(data)
    return stamp, can_id, payload


def read_log(path):
    frames = []
    handle = open(path, "r", encoding="ascii")
    try:
        for line in handle:
            parsed = parse_log_line(line)
            if parsed is not None:
                frames.append(parsed)
    finally:
        handle.close()
    return frames


def read_socket(ifname, seconds):
    if not hasattr(socket, "AF_CAN"):
        raise OSError("this Python has no SocketCAN support")
    sock = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
    try:
        sock.bind((ifname,))
    except OSError as exc:
        sock.close()
        raise OSError(
            "SocketCAN interface %s is not up (%s). This tool does not configure it."
            % (ifname, exc)
        )
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_TIMESTAMP, 1)
    sock.settimeout(0.2)
    frames = []
    start = None
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        try:
            raw, ancdata, _flags, _addr = sock.recvmsg(16, socket.CMSG_SPACE(32))
        except socket.timeout:
            continue
        can_id, dlc = struct.unpack_from("=IB", raw)
        can_id = can_id & 0x7FF
        payload = raw[8:8 + dlc]
        stamp = None
        for cmsg_level, cmsg_type, cmsg_data in ancdata:
            if cmsg_level == socket.SOL_SOCKET and cmsg_type == socket.SO_TIMESTAMP:
                sec, usec = struct.unpack("=ll", cmsg_data[: struct.calcsize("=ll")])
                stamp = sec + (usec / 1000000.0)
        if stamp is None:
            stamp = time.time()
        if start is None:
            start = stamp
        frames.append((stamp, can_id, payload))
    sock.close()
    return frames


def check_frames(frames):
    failures = []
    previous = {}
    gaps = {can_id: [] for can_id in MESSAGES}
    if len(frames) == 0:
        failures.append("no frames")
    for stamp, can_id, payload in frames:
        if can_id not in MESSAGES:
            failures.append("unexpected id 0x%03X" % can_id)
            continue
        spec = MESSAGES[can_id]
        if len(payload) != spec["dlc"]:
            failures.append("id 0x%03X dlc %d" % (can_id, len(payload)))
            continue
        value = value_of(payload, spec["dlc"])
        if can_id in previous:
            prev_stamp, prev_value = previous[can_id]
            dt = stamp - prev_stamp
            steps = int(round(dt / spec["period"]))
            if steps < 1:
                failures.append("id 0x%03X frames too close" % can_id)
            else:
                limit = max(0.002, 0.25 * spec["period"] * steps)
                if abs(dt - (steps * spec["period"])) > limit:
                    failures.append("id 0x%03X period %.6f" % (can_id, dt))
                if spec["decrement"]:
                    delta = (prev_value - value) % spec["modulus"]
                else:
                    delta = (value - prev_value) % spec["modulus"]
                if delta != (steps % spec["modulus"]):
                    failures.append(
                        "id 0x%03X step %d expected %d" % (can_id, delta, steps)
                    )
                gaps[can_id].append(dt / steps)
        previous[can_id] = (stamp, value)
    for can_id, samples in gaps.items():
        if len(samples) == 0:
            continue
        mean = sum(samples) / float(len(samples))
        period = MESSAGES[can_id]["period"]
        if abs(mean - period) / period > 0.001:
            failures.append("id 0x%03X mean period %.6f" % (can_id, mean))
    return failures


def main():
    parser = argparse.ArgumentParser(description="Validate HeartBeatCAN frames.")
    parser.add_argument("source", help="candump log file, or a SocketCAN interface that is already up")
    parser.add_argument("--seconds", type=float, default=2.0, help="how long to listen on a socket")
    args = parser.parse_args()
    try:
        if os.path.isfile(args.source):
            frames = read_log(args.source)
        else:
            frames = read_socket(args.source, args.seconds)
    except (OSError, ValueError) as exc:
        print(str(exc), file=sys.stderr)
        return 2
    failures = check_frames(frames)
    if len(failures) != 0:
        for item in failures:
            print(item)
        return 1
    print("heartbeat log ok (%d frames)" % len(frames))
    return 0


if __name__ == "__main__":
    sys.exit(main())
