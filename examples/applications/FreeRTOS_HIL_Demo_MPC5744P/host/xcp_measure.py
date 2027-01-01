#!/usr/bin/env python3
"""Read, write and record variables of the board over XCP.

  ./xcp_measure.py --a2l ../FreeRTOS_HIL_Demo_MPC5744P.a2l list PWM_
  ./xcp_measure.py --a2l ... read HIL_State ADC0_Voltage_V
  ./xcp_measure.py --a2l ... write Wave_Sine_Frequency_Hz 2.5
  ./xcp_measure.py --a2l ... record Wave_Time_ms Wave_Sine_Value --period 1 --seconds 2 > wave.csv

An element of an array: ADC0_Voltage_V[1].
"""
import argparse
import re
import sys
import time

from canbus import CanBus
from xcp import EVENTS, Xcp


def element(name):
    m = re.fullmatch(r"(\w+)\[(\d+)\]", name)
    return (m[1], int(m[2])) if m else (name, 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--a2l", required=True)
    ap.add_argument("--can", default="can0")
    ap.add_argument("action", choices=("list", "read", "write", "record"))
    ap.add_argument("names", nargs="*")
    ap.add_argument("--period", type=int, default=10, choices=sorted(EVENTS), help="ms")
    ap.add_argument("--seconds", type=float, default=5.0)
    args = ap.parse_args()
    x = Xcp(CanBus(args.can), args.a2l)
    if args.action == "list":
        for name in sorted(x.sym):
            if not args.names or any(name.startswith(n) for n in args.names):
                print(name)
        return 0
    x.connect()
    try:
        if args.action == "read":
            for n in args.names:
                name, i = element(n)
                v = x.read(name)
                print(n, v[i] if "[" in n else v)
        elif args.action == "write":
            name, i = element(args.names[0])
            value = float(args.names[1])
            fmt = x.sym[name].fmt
            x.write(name, value if fmt in "fd" else int(value), *([i] if i else []))
            print(name, x.read(name))
        else:
            odts = x.daq_setup([element(n) for n in args.names], args.period)
            print(",".join(args.names))
            x.daq_start(odts, lambda v: print(",".join("%.9g" % k for k in v)))
            time.sleep(args.seconds)
            x.daq_stop()
    finally:
        x.disconnect()
    return 0


if __name__ == "__main__":
    sys.exit(main())
