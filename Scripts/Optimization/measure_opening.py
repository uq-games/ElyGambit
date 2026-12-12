"""Summarize uninterrupted -EGProfileOpening captures, including slow frames."""

import argparse
import csv
import math
from pathlib import Path


def summarize(folder):
    with (folder / "opening.csv").open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    if not rows or rows[-1]["phase"] != "ready" or not any(row["phase"] == "click" for row in rows):
        raise ValueError(f"{folder}: incomplete opening")
    after = [row for row in rows if float(row["click_s"]) > 0]
    camera = [row for row in after if row["phase"] == "camera"]
    if len(camera) < 2:
        raise ValueError(f"{folder}: missing camera samples")
    print(f"{folder}: button to prepare {after[-1]['click_s']} s")
    for key in ("previews", "ready"):
        print(key, next((row["click_s"] for row in after if int(row[key])), "not observed"))
    for phase in ("camera", "wait", "entrance", "total"):
        times = sorted(float(row["frame_ms"]) for row in after if phase == "total" or row["phase"] == phase)
        if not times:
            print(f"{phase}: no frames")
            continue
        n = len(times)
        print(f"{phase}: {n} frames, {sum(times)/1000:.3f} s, {1000*n/sum(times):.2f} FPS, "
              f"P99 {times[math.ceil(n*.99)-1]:.2f} ms, max {times[-1]:.2f} ms, "
              f">50 ms {sum(t > 50 for t in times)}")
    steps = []
    turns = []
    for a, b in zip(camera, camera[1:]):
        steps.append(math.hypot(*(float(b[k])-float(a[k]) for k in ("x", "y", "z"))))
        turns.append(math.hypot(*((float(b[k])-float(a[k])+180) % 360-180 for k in ("pitch", "yaw", "roll"))))
    print(f"camera peak step {max(steps):.2f} cm, wrapped Euler delta {max(turns):.3f} deg")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    for path in parser.parse_args().folders:
        summarize(path)
