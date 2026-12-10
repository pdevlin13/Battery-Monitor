#!/usr/bin/env python3
"""Graph a downloaded session log (from tools/download.py) to a PNG.

    python tools/plot.py logs/session_0012.csv
    python tools/plot.py logs/*.csv --title "G/SP-012, 20 m CW"
    python tools/plot.py logs/session_0012.csv --warn 13.0 --crit 12.6

Voltage on top with the alarm thresholds and any alarm periods shaded,
current below. Gaps where the sensor had no readings are left blank.
Prints a summary (duration, mAh, Wh, average and peak current) for the
write-up. Rows are 10 s averages, so short TX peaks are smoothed: the
Stats screen's peak current is the true one.

Needs matplotlib:  pip install matplotlib
"""

import argparse
import csv
import glob
import math
import os
import sys

ROW_S = 10  # seconds per row


def load(path):
    t, v, a, w, mah, alarm = [], [], [], [], [], []
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            t.append(int(row["t_s"]))
            for col, out in (("V", v), ("A", a), ("W", w)):
                out.append(float(row[col]) if row[col] else math.nan)
            mah.append(float(row["mAh"]))
            alarm.append(int(row["alarm"]))
    if not t:
        raise ValueError("no rows")
    return t, v, a, w, mah, alarm


def hms(seconds):
    return f"{seconds // 3600}:{seconds // 60 % 60:02d}:{seconds % 60:02d}"


def summary(t, v, a, w, mah):
    have = [i for i in range(len(t)) if not math.isnan(v[i])]
    wh = sum(w[i] for i in have) * ROW_S / 3600
    duration = t[-1] - t[0] + ROW_S
    return {
        "duration": duration,
        "mAh": mah[-1],
        "Wh": wh,
        "avgA": sum(a[i] for i in have) / len(have) if have else math.nan,
        "maxA10s": max((a[i] for i in have), default=math.nan),
        "minV10s": min((v[i] for i in have), default=math.nan),
        "maxV10s": max((v[i] for i in have), default=math.nan),
        "gapRows": len(t) - len(have),
    }


def shade_alarms(ax, mins, alarm):
    """Shade runs of warning (amber) and critical (red)."""
    colours = {1: "#f5a623", 2: "#d0021b"}
    start = None
    for i in range(len(alarm) + 1):
        level = alarm[i] if i < len(alarm) else 0
        prev = alarm[i - 1] if i > 0 else 0
        if level != prev:
            if prev:
                # Each row covers the 10 s before its time stamp.
                ax.axvspan(mins[start] - ROW_S / 60, mins[i - 1], color=colours[prev],
                           alpha=0.18, lw=0)
            start = i


def draw(fig, path, title=None, warn=12.4, crit=12.0):
    """Draws the session into a matplotlib Figure. Returns (name, summary)."""
    t, v, a, w, mah, alarm = load(path)
    s = summary(t, v, a, w, mah)
    mins = [x / 60 for x in t]

    axv, axa = fig.subplots(2, 1, sharex=True)
    axv.plot(mins, v, color="#222222", lw=1.2)
    if warn:
        axv.axhline(warn, color="#f5a623", ls="--", lw=1, label=f"warning {warn:.2f} V")
    if crit:
        axv.axhline(crit, color="#d0021b", ls="--", lw=1, label=f"critical {crit:.2f} V")
    shade_alarms(axv, mins, alarm)
    axv.set_ylabel("Volts (10 s average)")
    if warn or crit:
        axv.legend(loc="lower left", fontsize=8, frameon=False)
    axv.grid(alpha=0.3)

    axa.plot(mins, a, color="#0077aa", lw=1.2)
    axa.set_ylabel("Amps (10 s average)")
    axa.set_xlabel("Minutes")
    axa.set_ylim(bottom=0)
    axa.grid(alpha=0.3)

    name = os.path.splitext(os.path.basename(path))[0]
    head = title or name
    fig.suptitle(f"{head}\n{hms(s['duration'])}, {s['mAh']:.0f} mAh, {s['Wh']:.1f} Wh, "
                 f"average {s['avgA']:.2f} A", fontsize=11)
    fig.tight_layout()
    return name, s


def summary_text(name, s):
    gaps = f"  ({s['gapRows']} rows without readings)" if s["gapRows"] else ""
    return (f"{name}: {hms(s['duration'])}  {s['mAh']:.0f} mAh  {s['Wh']:.2f} Wh  "
            f"avg {s['avgA']:.3f} A  max(10 s) {s['maxA10s']:.2f} A  "
            f"V {s['minV10s']:.2f}-{s['maxV10s']:.2f}{gaps}")


def plot(path, out, title, warn, crit):
    from matplotlib.figure import Figure
    fig = Figure(figsize=(10, 6))
    name, s = draw(fig, path, title, warn, crit)
    fig.savefig(out, dpi=150)
    print(summary_text(name, s))
    print(f"  -> {out}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("csv", nargs="+", help="session CSV file(s); wildcards allowed")
    ap.add_argument("--out", help="output folder (default: next to each CSV)")
    ap.add_argument("--title", help="title for the graph (default: file name)")
    ap.add_argument("--warn", type=float, default=12.4, help="warning line, 0 = none")
    ap.add_argument("--crit", type=float, default=12.0, help="critical line, 0 = none")
    args = ap.parse_args()
    try:
        import matplotlib  # noqa: F401
    except ImportError:
        sys.exit("matplotlib is needed: pip install matplotlib")

    paths = [p for pattern in args.csv for p in (glob.glob(pattern) or [pattern])]
    for path in paths:
        folder = args.out or os.path.dirname(path) or "."
        os.makedirs(folder, exist_ok=True)
        out = os.path.join(folder, os.path.splitext(os.path.basename(path))[0] + ".png")
        try:
            plot(path, out, args.title, args.warn, args.crit)
        except (OSError, ValueError, KeyError) as e:
            print(f"{path}: {e}")


if __name__ == "__main__":
    main()
