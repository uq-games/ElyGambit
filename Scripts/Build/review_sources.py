"""Measure actual Slate centre movement and check the launch column in staged action recordings."""
from __future__ import annotations

import argparse
import collections
import csv
import hashlib
import json
import math
from pathlib import Path

from review_numbers import require, scan


def stats(values):
    ordered = sorted(values)
    if not ordered:
        return {}
    return dict(count=len(ordered), median=round(ordered[(len(ordered)-1)//2], 3),
                p95=round(ordered[math.ceil(.95*len(ordered))-1], 3), max=round(ordered[-1], 3))


def trace(folder, legacy=False):
    launches = {}
    columns = ["frame", "seed", "subject", "head_x", "head_y", "origin_x", "origin_y"]
    sources = ["NumberBounds.csv"]
    if not legacy:
        sources.append("NumberOrigins.csv")
        with (folder / sources[1]).open("r", encoding="utf-8-sig", newline="") as stream:
            entries = csv.DictReader(stream)
            require(entries.fieldnames == columns, "invalid origins")
            for row in entries:
                key = int(row["seed"])
                require(key not in launches and len(row["subject"]) == 32 and int(row["subject"], 16) > 0,
                        ("bad origin", row))
                position = [float(row[k]) for k in columns[3:]]
                require(all(math.isfinite(v) for v in position), "invalid launch coordinates")
                launches[key] = dict(subject=row["subject"], frame=int(row["frame"]), **dict(zip(columns[3:], position)))
    groups = collections.defaultdict(list)
    for row in scan(folder / sources[0]):
        if row["opacity"] > 0:
            groups[row["seed"]].append(row)
    require(groups and (legacy or set(groups) == set(launches)), "missing visible source or label")
    metrics = collections.defaultdict(list)
    events = []
    for key, rows in groups.items():
        x = [r["x"] for r in rows]
        y = [r["y"] for r in rows]
        start = rows[0]
        require(all(a["frame"] < b["frame"] and a["progress"] <= b["progress"] for a, b in zip(rows, rows[1:])),
                ("discontinuous event", key))
        entry = dict(seed=key, frame=start["frame"], value=rows[-1]["value"], kind=start["kind"],
                     heavy=start["heavy"], span_x=max(x)-min(x),
                     drop=max((b-a for a, b in zip(y, y[1:])), default=0.),
                     rise=max(y)-min(y))
        still = [r["y"] for r in rows if r["progress"] >= .301]
        if len(still) > 1:
            entry["hold_delta"] = max(still)-min(still)
        if not legacy:
            point = launches[key]
            require(point["frame"] == entry["frame"], ("incorrect origin tick", key))
            entry.update(owner=point["subject"], launch_x=abs(x[0]-point["origin_x"]),
                         launch_y=point["origin_y"]-y[0], from_head=abs(x[0]-point["head_x"]))
        for col in ("launch_x", "launch_y", "from_head", "rise", "drop", "span_x", "hold_delta"):
            if col in entry:
                metrics[col].append(entry[col])
        events.append(entry)
    result = dict(files={name: hashlib.sha256((folder/name).read_bytes()).hexdigest() for name in sources},
                  count=len(events), metrics={name: stats(values) for name, values in metrics.items()},
                  units="Slate units in 1920x1080 PIE. Rise is observed, including short or truncated hits.")
    result["drifts"] = sum(e["span_x"] > .05 for e in events)
    result["drops"] = sum(e["drop"] > .05 for e in events)
    result["unstable"] = sum(e.get("hold_delta", 0) > .05 for e in events)
    if not legacy:
        result.update(owners=len({e["owner"] for e in events}),
                      outside_half_bar=sum(e["launch_x"] > 72 for e in events),
                      outside_bar=sum(e["launch_x"] > 144 for e in events),
                      below=sum(e["launch_y"] < 0 for e in events),
                      farthest=sorted(events, key=lambda e: -e["launch_x"])[:10])
    return result


def verify(result):
    require(result.get("owners", 0) >= 2 and result["count"] >= 10, "not a crowd")
    require(result["metrics"].get("hold_delta", {}).get("count", 0) >= 10, "too few plateaus")
    require(result["drifts"] == result["drops"] == result["unstable"] == 0, "labels move sideways, down or during hold")
    require(result["metrics"]["rise"]["max"] <= 40.05, "excess rise")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--legacy", action="store_true")
    group.add_argument("--strict", action="store_true")
    args = parser.parse_args()
    report = trace(args.folder, args.legacy)
    args.output.write_text(json.dumps(report, indent=2)+"\n", "utf8")
    print({k: v for k, v in report.items() if k not in ("files", "farthest", "units")})
    if args.strict:
        verify(report)
