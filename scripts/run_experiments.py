#!/usr/bin/env python3
"""Run experiments E1 to E4 of PLAN.md section 9 and write CSV files and charts.

Run from WSL after building:  python3 scripts/run_experiments.py
Standard library only.
"""
import argparse
import csv
import json
import os
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROGRAMS = ROOT / "reference" / "programs"
PREDICTORS = ["not_taken", "taken", "one_bit", "two_bit"]
COLORS = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100"]


def run(cli, program, forwarding="on", predictor="two_bit", entries=64):
    out = subprocess.run(
        [cli, "run", str(next(PROGRAMS.glob(program + "_*.s"))), "--json",
         "--forwarding", forwarding, "--predictor", predictor, "--entries", str(entries)],
        check=True, capture_output=True, text=True).stdout
    return json.loads(out)["metrics"]


def program_name(number):
    return next(PROGRAMS.glob(number + "_*.s")).stem


def experiments(cli):
    """Each experiment is a list of rows; a row is a dict of column to value."""
    def rows(configs, columns):
        with ThreadPoolExecutor() as pool:
            metrics = list(pool.map(lambda c: run(cli, **c), configs))
        return [{**c, "program": program_name(c["program"]), **{k: m[k] for k in columns}}
                for c, m in zip(configs, metrics)]

    e1 = rows([dict(program=p, forwarding=f) for p in ["02", "03", "06", "10"] for f in ["on", "off"]],
              ["cycles", "cpi", "data_stall_cycles"])
    for on, off in zip(e1[::2], e1[1::2]):
        on["speedup"] = off["speedup"] = round(off["cycles"] / on["cycles"], 3)
    e2 = rows([dict(program=p, predictor=k) for p in ["06", "07", "08", "10", "11"] for k in PREDICTORS],
              ["branches", "prediction_accuracy", "mispredictions", "control_flush_cycles"])
    e3 = rows([dict(program="16", predictor=k, entries=n) for k in ["one_bit", "two_bit"] for n in [64, 128]],
              ["branches", "mispredictions", "cycles"])
    e4 = rows([dict(program="10", forwarding=f, predictor=k) for f in ["on", "off"] for k in PREDICTORS],
              ["cycles", "retired", "startup_cycles", "data_stall_cycles", "control_flush_cycles"])
    return {"e1_forwarding": e1, "e2_predictors": e2, "e3_aliasing": e3, "e4_cycles": e4}


def axis_top(value):
    """The first multiple of four round steps that holds value."""
    scale = 1
    while True:
        for step in (1, 1.25, 1.5, 2, 2.5, 3, 4, 5, 6, 7.5):
            if 4 * step * scale >= value:
                return 4 * step * scale
        scale *= 10


def bar_chart(path, title, groups, series, values, stacked=False):
    """values[group][series] as an SVG bar chart."""
    width, height, left, top, bottom = 760, 340, 48, 56, 56
    plot_w, plot_h = width - left - 12, height - top - bottom
    peak = axis_top(max(sum(v) if stacked else max(v) for v in values))
    slot = plot_w / len(groups)
    bar = min(36, slot * 0.7 / (1 if stacked else len(series)))
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
           f'font-family="sans-serif" font-size="11" role="img" aria-label="{title}">',
           f'<rect width="{width}" height="{height}" fill="#ffffff"/>',
           f'<text x="{left}" y="18" font-size="14" font-weight="bold" fill="#191919">{title}</text>']
    x = left
    for name, color in zip(series, COLORS):
        out.append(f'<rect x="{x}" y="28" width="10" height="10" fill="{color}"/>'
                   f'<text x="{x + 14}" y="37" fill="#444444">{name}</text>')
        x += 24 + 7 * len(name)
    for i in range(5):
        y = top + plot_h * (1 - i / 4)
        out.append(f'<line x1="{left}" x2="{width - 12}" y1="{y:.1f}" y2="{y:.1f}" stroke="#e7e5e4"/>'
                   f'<text x="{left - 6}" y="{y + 4:.1f}" text-anchor="end" fill="#666666">{peak * i / 4:g}</text>')
    for g, (group, row) in enumerate(zip(groups, values)):
        start = left + slot * g + (slot - bar * (1 if stacked else len(series))) / 2
        base = top + plot_h
        for s, value in enumerate(row):
            h = plot_h * value / peak
            bx = start if stacked else start + s * bar
            by = base - h if stacked else top + plot_h - h
            out.append(f'<rect x="{bx:.1f}" y="{by:.1f}" width="{bar - 2:.1f}" height="{h:.1f}" fill="{COLORS[s]}" '
                       f'stroke="#ffffff" stroke-width="1"><title>{group}, {series[s]}: {value}</title></rect>')
            if stacked:
                base -= h
        out.append(f'<text x="{left + slot * (g + 0.5):.1f}" y="{top + plot_h + 16}" text-anchor="middle" '
                   f'fill="#444444">{group}</text>')
    out.append("</svg>")
    path.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")


def charts(results, directory):
    e1 = results["e1_forwarding"]
    bar_chart(directory / "e1_forwarding.svg", "E1: cycles with and without forwarding",
              [r["program"] for r in e1[::2]], ["forwarding on", "forwarding off"],
              [[on["cycles"], off["cycles"]] for on, off in zip(e1[::2], e1[1::2])])
    e2 = results["e2_predictors"]
    bar_chart(directory / "e2_predictors.svg", "E2: prediction accuracy (%)",
              [r["program"] for r in e2[::4]], PREDICTORS,
              [[round(100 * r["prediction_accuracy"], 1) for r in e2[i:i + 4]] for i in range(0, len(e2), 4)])
    e3 = results["e3_aliasing"]
    bar_chart(directory / "e3_aliasing.svg", "E3: mispredictions by table size",
              ["one_bit", "two_bit"], ["64 entries", "128 entries"],
              [[e3[0]["mispredictions"], e3[1]["mispredictions"]], [e3[2]["mispredictions"], e3[3]["mispredictions"]]])
    e4 = results["e4_cycles"]
    bar_chart(directory / "e4_cycles.svg", "E4: where the cycles go, 10_bubble_sort",
              [f'{r["forwarding"]}/{r["predictor"]}' for r in e4],
              ["completed", "startup", "data stall", "control flush"],
              [[r["retired"], r["startup_cycles"], r["data_stall_cycles"], r["control_flush_cycles"]] for r in e4],
              stacked=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    default_cli = os.path.expanduser("~/.cache/specula-build/native/specula")
    parser.add_argument("--cli", default=default_cli, help="path to the specula program")
    parser.add_argument("--out", type=Path, default=ROOT / "docs" / "results")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    results = experiments(args.cli)
    for name, rows in results.items():
        with open(args.out / f"{name}.csv", "w", encoding="utf-8", newline="") as handle:
            writer = csv.DictWriter(handle, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
        print(f"wrote {name}.csv ({len(rows)} rows)")
    charts(results, args.out)


if __name__ == "__main__":
    main()
