#!/usr/bin/env python3
"""report.py FOLDER: report.md from the newest JSON result in the folder"""
import glob
import json
import os
import sys


def markdown(data):
    res = data["results"]
    n = {k: sum(r["result"] == k for r in res) for k in ("pass", "fail", "skipped", "not run")}
    out = ["# Regression on the %s" % data["where"], "",
           "%s: %d passed, %d failed, %d skipped, %d not run." % (
               data["time"], n["pass"], n["fail"], n["skipped"], n["not run"]), "",
           "| Test | | Result | Value | Note |", "| --- | --- | --- | --- | --- |"]
    for r in res:
        value = "" if r["value"] is None else "%.4g %s" % (r["value"], r["unit"])
        out.append("| %s | %s | %s | %s | %s |" % (r["id"], r["name"], r["result"],
                                                  value.strip(), r["note"]))
    return "\n".join(out) + "\n"


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else "reports"
    files = sorted(glob.glob(os.path.join(folder, "*.json")), key=os.path.getmtime)
    if not files:
        sys.exit("no results in %s: run make test-hil or make test-sil" % folder)
    with open(files[-1], encoding="utf-8") as f:
        text = markdown(json.load(f))
    with open(os.path.join(folder, "report.md"), "w", encoding="utf-8") as f:
        f.write(text)
    print(text, end="")


if __name__ == "__main__":
    main()
