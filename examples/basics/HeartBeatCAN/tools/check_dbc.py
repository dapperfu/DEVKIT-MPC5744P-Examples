#!/usr/bin/env python3
"""Check HeartBeatCAN.dbc names the four messages, little-endian signals, and cycle times."""

import sys


REQUIRED = (
    (256, 1, 1000, "0|8@1+"),
    (257, 1, 500, "0|8@1+"),
    (258, 2, 100, "0|16@1+"),
    (259, 2, 50, "0|16@1+"),
)


def main():
    path = sys.argv[1]
    text = open(path, "r", encoding="ascii").read()
    failed = 0
    for can_id, dlc, cycle, signal in REQUIRED:
        header = "BO_ %d " % can_id
        if header not in text:
            print("missing message %d" % can_id)
            failed += 1
            continue
        start = text.index(header)
        line = text[start:].splitlines()[0]
        parts = line.split()
        if len(parts) < 4 or parts[3].rstrip(":") != str(dlc):
            print("bad dlc for %d: %s" % (can_id, line))
            failed += 1
        block = text[start:].split("\n\n", 1)[0]
        if signal not in block:
            print("signal for %d is not little-endian %s" % (can_id, signal))
            failed += 1
        cycle_line = 'BA_ "GenMsgCycleTime" BO_ %d %d;' % (can_id, cycle)
        if cycle_line not in text:
            print("missing cycle %d ms for %d" % (cycle, can_id))
            failed += 1
    if failed == 0:
        print("dbc ok")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
