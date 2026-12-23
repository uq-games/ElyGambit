"""Screen for the UE red warning overlay in original 1080p PNGs. This is not a pool measurement."""
import argparse
import io
import json
from hashlib import sha256
from pathlib import Path

import numpy as np
from PIL import Image


def find_warning(pixels):
    # UE renders debug messages against a drop shadow at the left margin. Look for
    # adjacent text-height rows across a wide area, not isolated damage numbers.
    r, g, b = pixels.transpose(2, 0, 1)
    ink = (r >= 182) & (g <= 75) & (b <= 75)
    candidates = np.flatnonzero(ink[:, :64].any(axis=1))
    for top in candidates:
        band = ink[top:top+14]
        columns = np.where(band.any(axis=0))[0]
        if len(columns) < 68 or (band.sum(axis=1) >= 16).sum() < 4:
            continue
        # Count separate vertical strokes within the same line. Solid health bars,
        # hero portraits and particles do not have this fine spacing.
        for run in np.split(columns, np.where(np.diff(columns) > 26)[0]+1):
            if len(run) < 65 or int(run[-1]-run[0]) < 148:
                continue
            region = band[:, run[0]:run[-1]+1]
            edges = np.count_nonzero(region[:, :-1] != region[:, 1:], axis=1)
            if run[0] < 55 and (edges >= 28).sum() >= 3:
                return [int(run[0]), int(top), int(run[-1])+1, int(top)+len(band)]
            # The boss HUD can darken the middle of the warning past the red
            # threshold. Check its visible prefix AND its text-like suffix on
            # the same rows. A stray speck in a different row must not match.
            prefix = band[:, :55]
            left_edges = np.count_nonzero(prefix[:, :-1] != prefix[:, 1:], axis=1)
            if run[0] >= 55 and ((edges >= 36) & (left_edges >= 3)).sum() >= 4:
                return [int(columns[0]), int(top), int(run[-1])+1, int(top)+len(band)]
    return None


def inspect(path, expected):
    raw = path.read_bytes()
    digest = sha256(raw).hexdigest()
    if expected and digest != expected:
        raise ValueError(f"Changed source: {path}")
    with Image.open(io.BytesIO(raw)) as image:
        if image.format != "PNG" or image.size != (1920, 1080):
            raise ValueError(f"Expected 1920x1080 PNG: {path}")
        box = find_warning(np.asarray(image.crop((0, 0, 1120, 330)).convert("RGB")))
    return digest, box


def examine(folder, direct, boards=False):
    sources = {}
    if direct:
        sources.update({p:None for p in sorted(folder.glob("*.png"))})
    else:
        for receipt in sorted(folder.glob("**/Sheets/frames.json")):
            doc = json.loads(receipt.read_text("utf-8-sig"))
            for exposures in doc["samples"].values():
                for entry in exposures:
                    path = receipt.parent.parent / entry["file"]
                    if path.name != entry["file"] or path in sources:
                        raise ValueError(f"Invalid or duplicate shot: {path}")
                    sources[path] = entry["sha256"]
            if boards:
                for path in sorted(receipt.parent.parent.glob("*_Board.png")):
                    sources.setdefault(path, None)
    if not sources:
        raise ValueError(f"No source samples: {folder}")
    readings, flagged = {}, {}
    for file, expected in sources.items():
        digest, box = inspect(file, expected)
        key = file.relative_to(folder).as_posix()
        readings[key] = digest
        if box:
            flagged[key] = box
    return dict(samples=len(readings), unique=len(set(readings.values())),
                candidates=flagged, captures=readings)


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("folder", type=Path)
    cli.add_argument("output", type=Path)
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--direct", action="store_true", help="Scan top-level 1080p PNGs without contact sheets")
    mode.add_argument("--boards", action="store_true", help="Also check setup shots beside sampled series")
    cli.add_argument("--strict", action="store_true", help="Fail on any candidate for manual inspection")
    args = cli.parse_args()
    report = examine(args.folder, args.direct, args.boards)
    print(args.folder, report["samples"], report["unique"], len(report["candidates"]), list(report["candidates"])[:6])
    if args.output.suffix.lower() != ".json":
        raise ValueError("Provide a new JSON file for the report")
    with args.output.open("x", encoding="utf8") as stream:
        json.dump(report, stream, indent=2, ensure_ascii=False)
        stream.write("\n")
    if args.strict and report["candidates"]:
        raise SystemExit("Review the marked areas of the originals")
