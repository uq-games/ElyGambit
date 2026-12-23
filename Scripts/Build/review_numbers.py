"""Measure ink clearance during live stage-seven action review. The padded rectangles
include outlines, shadow and room for rotation. They are not a glyph mask.
"""
from __future__ import annotations

import argparse
import csv
from hashlib import sha256
from itertools import combinations, groupby
import json
from math import isfinite
from pathlib import Path
import re


def overlap(a, b):
    """Intersection as a fraction of the smaller full rectangle."""
    area = 1.
    for axis in "xy":
        half = "half_" + axis
        size = min(a[axis] + a[half], b[axis] + b[half]) - max(a[axis] - a[half], b[axis] - b[half])
        if size <= 0:
            return 0.
        area *= size
    return area / (4. * min(a["half_x"] * a["half_y"], b["half_x"] * b["half_y"]))


def require(condition, problem):
    if not condition:
        raise ValueError(problem)


FIELDS = "frame,index,seed,value,kind,heavy,progress,opacity,x,y,half_x,half_y,scale".split(",")


def scan(path):
    previous = -1
    with path.open("r", newline="", encoding="utf-8-sig") as stream:
        rows = csv.DictReader(stream)
        require(rows.fieldnames == FIELDS, "unrecognized number capture columns")
        for index, row in enumerate(rows, 2):
            require(None not in row and None not in row.values(), ("bad row width", index))
            values = {key: (int(value) if key in ("frame", "index", "seed", "value", "kind", "heavy")
                            else float(value)) for key, value in row.items()}
            require(all(map(isfinite, values.values())) and 0 <= values["progress"] <= 1 and
                    0 <= values["opacity"] <= 1 and values["scale"] > 0 and values["frame"] >= previous,
                    ("invalid sample", index))
            require(values["heavy"] in (0, 1) and values["seed"] >= 0, ("bad identity", index))
            require(values["half_x"] > 0 and values["half_y"] > 0, ("empty bounds", index))
            previous = values["frame"]
            yield values


def analyze(folder):
    source = folder / "NumberBounds.csv"
    events = (folder / "automation.log").read_text("utf8", errors="replace")
    shots = {int(at): name for name, at in
             re.findall(r"EG campaign FX frame=(Live7_\w+) age=[\d.]+ stage=7 tick=(\d+)", events)}
    require(shots, "no stage seven live cue captures")
    report = dict(sha256=sha256(source.read_bytes()).hexdigest(),
                  definition="Stage 7 combat with active HUD. Strong = both alpha >= .5. "
                             "Ratio = overlap area / smaller padded text rectangle. "
                             "Severe >= .25, near-total >= .70. All entries in the CSV.",
                  frames=0, rows=0, simultaneous=0, peak=0, strongPairs=0, mixedOpacityOverlaps=0,
                  touches=0, severe=0, critical=0, severeFrames=0, obscuredFrames=0,
                  duplicateIDs=0, worst=0., severeRuns=0, longestRun=0, shots=len(shots), affectedShots=[])
    runs, worst = {}, []
    for tick, group in groupby(scan(source), key=lambda item: item["frame"]):
        items = list(group)
        require([it["index"] for it in items] == list(range(len(items))), ("invalid display order", tick))
        report["frames"] += 1
        report["rows"] += len(items)
        report["peak"] = max(report["peak"], len(items))
        report["duplicateIDs"] += len(items) - len({item["seed"] for item in items})
        report["simultaneous"] += sum(it["opacity"] >= .5 for it in items) >= 2
        before = report["severe"]
        for a, b in combinations(items, 2):
            strong = min(a["opacity"], b["opacity"]) >= .50
            ratio = overlap(a, b)
            if not strong:
                report["mixedOpacityOverlaps"] += ratio >= .25
                continue
            report["strongPairs"] += 1
            report["touches"] += ratio > 0.
            report["worst"] = max(report["worst"], ratio)
            if ratio < .25:
                continue
            pair = tuple(sorted((a["seed"], b["seed"])))
            prior, n = runs.get(pair, (-2, 0))
            if prior != tick - 1:
                n = 0
                report["severeRuns"] += 1
            runs[pair] = (tick, n + 1)
            report["longestRun"] = max(report["longestRun"], n+1)
            report["severe"] += 1
            report["critical"] += int(a["heavy"] or b["heavy"])
            worst.append(dict(frame=tick, ratio=round(ratio, 4), left=a, right=b))
        if report["severe"] != before:
            report["severeFrames"] += 1
            report["obscuredFrames"] += max(o["ratio"] for o in worst[before:]) >= .7
            if tick in shots:
                report["affectedShots"].append(shots[tick])
    require(report["frames"] > 0 and report["simultaneous"] and report["strongPairs"], "no live combat numbers")
    report["worst"] = round(report["worst"], 5)
    report["highest"] = sorted(worst, key=lambda row: -row["ratio"])[:20]
    return report


def verify(report):
    """Conservative gate for multi-unit finale captures. Keep the failure data on disk."""
    require(report["shots"] >= 10, "missing hero or boss sequence")
    require(report["frames"] >= 120 and report["simultaneous"] >= 60 and report["peak"] >= 3,
            "insufficient overlapping flight time")
    require(report["duplicateIDs"] == 0, "duplicate active flight")
    require(report["severeFrames"] == 0, "visible hit boxes collide, inspect NumberReview.json")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--strict", action="store_true", help="require a readable live stage seven sequence")
    args = parser.parse_args()
    result = analyze(args.folder)
    (args.folder / "NumberReview.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    print({k: v for k, v in result.items() if k not in ("highest", "definition", "sha256")})
    if args.strict:
        verify(result)
