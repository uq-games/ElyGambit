"""Verify the screenshots and receipts emitted by EGReviewPIE. No editor communication."""
import argparse
import hashlib
import json
import re
from pathlib import Path

import numpy as np
from PIL import Image


def require(expression, what):
    if not expression:
        raise ValueError(what)


def load(file):
    return json.loads(file.read_text("utf-8-sig"))


def summarize(values):
    return {"samples": len(values), "min": min(values), "max": max(values)} if values else {}


def scan_corner(image):
    """Flag possible UE message rows. Detection is advisory; inspect raw frames and RHI counters too."""
    rgb = np.asarray(image.crop((0, 0, 750, 240)).convert("RGB"))
    pixels = (rgb[:, :, 0] >= 135) & (rgb[:, :, 1] <= 56) & (rgb[:, :, 2] <= 56)
    y, x = np.where(pixels)
    if len(y) < 45:
        return []
    # Look for small lines of text spread over the top-left area. Exclude isolated leaves, embers etc.
    rows = np.nonzero(np.bincount(y, minlength=240) >= 10)[0]
    return [int(i) for i in rows if np.min(x[y == i]) < 125 and np.ptp(x[y == i]) > 135]


def verify_group(folder):
    name = folder.name
    index = load(folder / "Automation" / "index.json")
    require(index["failed"] == 0 and index["succeeded"] + index["succeededWithWarnings"] == 1,
            f"{name} did not pass automation")
    report = next(t for t in index["tests"] if t["fullTestPath"] == "ElyGambit.Integration.FullFlow.Review")
    text = "\n".join(e["event"]["message"] for e in report["entries"])
    expected = int(re.search(rf"REVIEW=checked set={re.escape(name)} captures=(\d+)", text)[1])
    groups = load(folder / "Sheets" / "frames.json")["samples"]
    details = load(folder / "BoardDetail" / "frames.json")["samples"]
    files = set()
    alerts = {}
    for series, entries in groups.items():
        require(len(entries) == 6 and len(details[series]) == 6, series)
        for directory in ("Sheets", "BoardDetail"):
            require((folder / directory / f"{series}.jpg").is_file(), "Missing contact sheet " + series)
        for i, entry in enumerate(entries):
            file = folder / entry["file"]
            require(file.stem == f"{series}_{i + 1:02d}", f"Unexpected filename: {file}")
            digest = hashlib.sha256(file.read_bytes()).hexdigest()
            require(digest == entry["sha256"] == details[series][i]["sha256"] and digest not in files, file)
            files.add(digest)
            with Image.open(file) as image:
                require(image.size == (1920, 1080), file)
                candidate = scan_corner(image)
                if candidate:
                    alerts[file.name] = candidate
    require(len(files) == expected, name)
    rates = {}
    for series, clip, rate, duration in re.findall(r"review (\S+) clip=(\S+) speed=([\d.]+) span=([\d.]+)", text):
        speed = float(rate)
        peak = 1.45 if series.endswith("Ultimate") else 2.25
        require(0 < speed <= peak + .001, f"{clip}: {speed}")
        rates[series] = {"clip": clip, "rate_at_start": speed, "sample_span": float(duration)}
    seats = {}
    for series, slot, yaw, gap in re.findall(r"seat (\S+) f=\d+ slot=(\d+) delta=([-\d.]+) gap=([\d.]+)", text):
        channel = seats.setdefault(f"{slot}-" + ("dismount" if "VillV_Ultimate" in series else "riding"), [])
        channel.append((abs(float(yaw)), float(gap)))
    parts = re.findall(r"part \S+ f=\d+ SK_C1_Bow radius=([\d.]+) dist=([\d.]+)", text)
    motions = re.findall(r"motion \S+ f=\d+ speed=([\d.]+) pitch=([-\d.]+)", text)
    grip = re.search(r"grip ticks=(\d+) missing=(\d+) max_gap=([\d.]+) min_radius=([\d.]+)", text)
    slot = re.search(r"Curtain slots checked=(\d+)", text)
    if grip:
        require(int(grip[1]) >= expected and int(grip[2]) == 0 and
                float(grip[3]) <= .5 and float(grip[4]) >= 150, "Grip continuity")
    return dict(frames=len(files), series=len(groups), corner_candidates=alerts, actions=rates,
                observed_grip=dict(ticks=int(grip[1]), missing=int(grip[2]), gap_cm=float(grip[3]),
                                   radius_cm=float(grip[4])) if grip else None,
                checked_slots=int(slot[1]) if slot else None,
                seat={key: dict(yaw=summarize([v[0] for v in rows]), cm=summarize([v[1] for v in rows]))
                      for key, rows in seats.items()}, bow_radius_cm=summarize([float(v[0]) for v in parts]),
                hand_gap_cm=summarize([float(v[1]) for v in parts]),
                movement_cm_s=summarize([float(v[0]) for v in motions]),
                lean_deg=summarize([float(v[1]) for v in motions]))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("groups", nargs="+")
    parser.add_argument("--motion-final", action="store_true",
                        help="Require all closing casts and the continuous per-tick attachment observer.")
    args = parser.parse_args()
    result = {}
    for group in args.groups:
        result[group] = info = verify_group(args.folder / group)
        print(group, info["series"], "series", info["frames"], "frames", len(info["corner_candidates"]), "inspect")
    if args.motion_final:
        require(result["Focus"]["observed_grip"] is not None, "Missing per-tick bow measurements")
        require(result["Focus"]["hand_gap_cm"]["samples"] == result["Focus"]["frames"] and
                result["Focus"]["hand_gap_cm"]["max"] <= .5, "Missing sampled attachment")
        for channel in ("0-riding", "1-riding"):
            seat = result["Focus"]["seat"][channel]
            require(seat["yaw"]["max"] <= 1 and seat["cm"]["max"] <= 1, "Seat alignment")
        for name, count in {"Curtain": 11, "CurtainChord": 7, "CurtainBloom": 1, "CurtainDawn": 0}.items():
            slots = result[name]["checked_slots"]
            require(slots is not None and slots >= count, f"{name}: incomplete body sections")
    (args.folder / "review.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
