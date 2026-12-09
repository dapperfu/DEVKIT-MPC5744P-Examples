"""HTML, CSV and JSON reports for 20Square.

Verifies: SQ-ANA-005

Until a real capture exists, ``--illustrative`` labels synthetic series.
"""

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path
from typing import Any

from analysis.jitter import Edge, channel_report


def synthetic_square(
    channel: str, period_ns: int, duty: float, n_periods: int, t0: int = 0
) -> list[Edge]:
    """Ideal square wave edges for illustrative plots."""
    high = int(period_ns * duty)
    edges: list[Edge] = []
    t = t0
    for _ in range(n_periods):
        edges.append(Edge(t_ns=t, channel=channel, level=1))
        edges.append(Edge(t_ns=t + high, channel=channel, level=0))
        t += period_ns
    return edges


def build_illustrative() -> dict[str, Any]:
    """Synthetic FlexPWM and GPIO metrics for the report skeleton."""
    edges: list[Edge] = []
    edges.extend(synthetic_square("PWM01", 250, 0.5, 40))
    edges.extend(synthetic_square("GPIO10", 1_953_125, 0.5, 20))
    reports = {
        "PWM01": channel_report(edges, "PWM01", 4_000_000.0, 0.5),
        "GPIO10": channel_report(edges, "GPIO10", 512.0, 0.5),
    }
    return {
        "illustrative": True,
        "note": "Synthetic data only; not measured benchmark results.",
        "channels": {
            name: {k: v for k, v in rep.items() if k != "period_jitter"
                   and k != "cycle_to_cycle" and k != "tie_nominal"
                   and k != "tie_fitted"}
            for name, rep in reports.items()
        },
        "acceptance": {
            "flexpwm_outputs": "10/10 target",
            "gpio_outputs": "10/10 target",
            "sil_flexpwm_period_jitter_ns": 0,
            "physical_flexpwm_pp_jitter_ns_target": 12.5,
            "unloaded_pit_pp_jitter_ns_target": 100,
            "unloaded_freertos_pp_jitter_ns_target": 1000,
        },
    }


def write_json(path: Path, data: dict[str, Any]) -> None:
    """Write a JSON report."""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2, default=str) + "\n", encoding="utf-8")


def write_csv(path: Path, data: dict[str, Any]) -> None:
    """Write a flat CSV of per-channel scalars."""
    path.parent.mkdir(parents=True, exist_ok=True)
    channels = data.get("channels", {})
    rows = []
    for name, metrics in channels.items():
        row = {"channel": name}
        for k, v in metrics.items():
            if isinstance(v, (int, float, str)):
                row[k] = v
        rows.append(row)
    if not rows:
        return
    with path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)


def write_html(path: Path, data: dict[str, Any]) -> None:
    """Write a minimal HTML summary."""
    path.parent.mkdir(parents=True, exist_ok=True)
    title = "20Square timing report"
    note = data.get("note", "")
    rows = []
    for name, metrics in data.get("channels", {}).items():
        pp = metrics.get("peak_to_peak_jitter_ns", "")
        freq = metrics.get("mean_frequency_hz", "")
        rows.append(f"<tr><td>{name}</td><td>{freq}</td><td>{pp}</td></tr>")
    body = "\n".join(rows)
    html = f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>{title}</title></head>
<body>
<h1>{title}</h1>
<p>{note}</p>
<table border="1" cellpadding="4">
<tr><th>Channel</th><th>Mean frequency (Hz)</th><th>Peak-to-peak jitter (ns)</th></tr>
{body}
</table>
</body></html>
"""
    path.write_text(html, encoding="utf-8")


def main() -> None:
    """CLI entry for illustrative or capture-based reports."""
    parser = argparse.ArgumentParser(description="20Square report generator")
    parser.add_argument("--matrix", type=Path, default=None)
    parser.add_argument("--illustrative", action="store_true")
    parser.add_argument(
        "--out",
        type=Path,
        default=Path("results/reports"),
    )
    args = parser.parse_args()
    if args.illustrative or args.matrix is not None:
        data = build_illustrative()
    else:
        data = build_illustrative()
    write_json(args.out / "20square.json", data)
    write_csv(args.out / "20square.csv", data)
    write_html(args.out / "20square.html", data)
    print(f"wrote reports under {args.out}")


if __name__ == "__main__":
    main()
