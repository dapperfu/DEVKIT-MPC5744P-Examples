#!/usr/bin/env python3
"""Send packets to the OpenSDA serial port of the board and check the echo.

  ./uart_test.py /dev/ttyACM0 --count 1000
"""
import argparse
import random
import sys
import time

from serialport import SerialPort, exchange

PATTERNS = [bytes([0x55]) * 32, bytes([0xAA]) * 32, bytes(1 << (i % 8) for i in range(32)),
            bytes(0xFF ^ (1 << (i % 8)) for i in range(32)), None]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--count", type=int, default=500)
    args = ap.parse_args()
    port = SerialPort(args.port, args.baud)
    rng, bad, t0 = random.Random(1), 0, time.time()
    for i in range(args.count):
        data = PATTERNS[i % len(PATTERNS)] or rng.randbytes(32)
        bad += exchange(port, 0x01, data, 0.5) != data
    print("%d packets, %d bad, %.0f bytes/s each way" % (
        args.count, bad, 32 * args.count / (time.time() - t0)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
