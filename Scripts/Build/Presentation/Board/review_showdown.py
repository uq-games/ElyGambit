"""Inspect original 1920x1080 Showdown captures. Fixed apertures belong to this particular HUD and station camera."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont


def load(folder, key, n):
    with Image.open(folder / f"{key}_{n:02d}.png") as image:
        if image.size != (1920, 1080) or image.format != "PNG":
            raise ValueError((image.filename, image.size))
        return np.array(image.convert("RGB"))


def montage(folder, out, key, areas):
    font = ImageFont.truetype("C:/Windows/Fonts/consola.ttf", 15)
    height = sum(hi-lo+26 for _, (_, lo, _, hi) in areas)
    width = max((hi-lo)*5 for _, (lo, _, hi, _) in areas)
    sheet = Image.new("RGB", (width, height), "#11141c")
    draw = ImageDraw.Draw(sheet)
    y = 0
    for name, (x0, y0, x1, y1) in areas:
        for i in range(1, 6):
            x = (i-1)*(x1-x0)
            picture = Image.fromarray(load(folder, name, i)[y0:y1, x0:x1])
            sheet.paste(picture, (x, y))
            draw.text((x+9, y+y1-y0+3), f"{name}  {i}", font=font, fill="#eed4a2")
        y += y1-y0+26
    sheet.save(out / (key+".jpg"), quality=97, subsampling=0)


def count(region, colors, ref=None):
    rgb = region.astype("int16")
    red, green, blue = rgb.transpose(2, 0, 1)
    if colors == "rose":
        mask = (red > 224) & (blue > 158) & (red-green > 4)
    elif colors == "plasma":
        mask = (blue > 223) & (blue-red > 9) & (blue-green > 26)
    elif colors == "flash":
        mask = (red > 235) & (blue > 211) & (green > 159)
    elif colors == "white":
        mask = (red > 246) & (blue > 237) & (green > 240)
    else:
        raise ValueError(colors)
    if ref is not None:
        mask &= np.abs(rgb-ref.astype("int16")).max(2) > 45
    _, _, stats, _ = cv2.connectedComponentsWithStats(mask.astype(np.uint8), connectivity=8)
    main = max(stats[1:], key=lambda row: row[4], default=[0]*5)
    return dict(pixels=int(mask.sum()), largest=list(map(int, main)),
                rows=int(mask.any(1).sum()), columns=int(mask.any(0).sum()))


def sweep(folder, name, box):
    # Sample after the slide-in and card lift have completed.
    a, b, c, d = box
    first, last = [load(folder, name, i)[b:d, a:c].astype("int16") for i in (4, 5)]
    diff = np.abs(last-first)
    return dict(xyxy=box, pixels=int(diff.shape[0]*diff.shape[1]), changed=int((diff.max(2) > 10).sum()),
                max_channel=int(diff.max()), mean_abs=round(float(diff.mean()), 3))


def scan(folder, output=None):
    index = json.loads((folder / "Sheets/frames.json").read_text("utf8"))["samples"]
    evidence = {}
    for key, sequence in index.items():
        if len(sequence) != 5:
            raise ValueError("Missing sample " + key)
        for i, row in enumerate(sequence, 1):
            image = folder / f"{key}_{i:02d}.png"
            if image.name != row["file"] or sha256(image.read_bytes()).hexdigest() != row["sha256"]:
                raise ValueError(image)
            evidence[image.name] = row["sha256"]
    if len(evidence) != 105:
        raise ValueError("Incomplete 21 x 5 photograph set")
    log = (folder / "automation.log").read_text("utf8", errors="replace")
    slots = set(re.findall(r"SHOWDOWN=checked captures=105 receipts=5 slot=([0-3]) pressure=50-80-65 rolls=7", log))
    if len(slots) != 1:
        raise ValueError("Missing or ambiguous offer position")
    slot = int(slots.pop())
    x = 351+298*slot
    left = (53, 424, 486, 895)
    right = (1196, 32, 1629, 419)
    leftbeam = (396, 0, 653, 444)
    rightbeam = (660, 135, 917, 650)
    sides = ("Victory", "Defeat")
    cuts = {
        "Offers": [(f"Shop_{v}", (x-6, 53, x+283, 638)) for v in ("Tainted", "Hover", "Clean")],
        "Back": [(f"Shop_{v}", (x-6, 53, x+283, 515)) for v in ("Safe", "Missed", "Sold")],
        "Meter": [(f"Pressure_{v}", (790, 0, 1390, 425)) for v in ("Open", "Preview", "Low", "High", "Deep")],
        "Pressure": [(f"{v}_{t}", (738, 0, 1182, 100)) for v in sides for t in ("Challenge", "Hit", "Recover")],
        "Rose": [("Victory_Challenge", left), ("Victory_Hit", right), ("Victory_Recover", left)],
        "Thorn": [("Defeat_Challenge", right), ("Defeat_Hit", left), ("Defeat_Recover", right)],
        "Column": [(f"{side}_{beat}", box) for side, box in zip(sides, (leftbeam, rightbeam))
                   for beat in ("Hold", "Hit")],
    }
    dest = output or (folder / "Close")
    dest.mkdir(exist_ok=True)
    for name, areas in cuts.items():
        montage(folder, dest, name, areas)
    stats = dict(slot=slot, beams={}, midpoint={}, source={}, eye={}, signals={}, distinct=len(set(evidence.values())))
    for side, rect, start, color, box in (
        ("Victory", leftbeam, left, "rose", (595, 182, 1215, 451)),
        ("Defeat", rightbeam, right, "plasma", (785, 118, 1385, 335)),
    ):
        a, b, c, d = rect
        stats["beams"][side] = [count(load(folder, side+"_Hit", j)[b:d, a:c], "white") for j in range(1, 6)]
        a, b, c, d = box
        pre = load(folder, side+"_Challenge", 1)
        stats["midpoint"][side] = count(load(folder, side+"_Flight", 3)[b:d, a:c], color, pre[b:d, a:c])
        a, b, c, d = start
        stats["source"][side] = count(load(folder, side+"_Challenge", 5)[b:d, a:c], "flash", pre[b:d, a:c])
    for state in ("Tainted", "Hover"):
        values = []
        key = "Shop_"+state
        for j in range(1, 6):
            rgb = load(folder, key, j)[212:254, x+89:x+187]
            values.append(round(float(np.mean(rgb @ [.2126, .7152, .0722])), 1))
        stats["eye"][state] = values
        stats["signals"][state+"Rim"] = sweep(folder, key, (x+1, 138, x+14, 345))
        stats["signals"][state+"Eyes"] = sweep(folder, key, (x+91, 196, x+189, 258))
    for state, end in (("Open", 1037), ("High", 1207)):
        stats["signals"][state+"River"] = sweep(folder, "Pressure_"+state, (860, 74, end, 83))
    errors = []
    if min(stats["eye"]["Hover"]) < .86*stats["eye"]["Tainted"][-1]:
        errors.append("obstructed face")
    for name, signal in stats["signals"].items():
        if name.endswith("Eyes"):
            if signal["max_channel"] > 2:
                errors.append("animated eye region in settled " + name)
        elif signal["max_channel"] <= 10 or signal["changed"] < .02*signal["pixels"]:
            errors.append("stationary " + name)
    for side, beams in stats["beams"].items():
        if max(b["largest"][3] for b in beams) >= 140:
            errors.append("repeated lethal column in " + side)
    stats["violations"] = errors
    (dest / "measurements.json").write_text(json.dumps(stats, indent=2)+"\n", "utf8")
    return stats


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--out", type=Path, help="Write to a separate directory when checking older captures")
    parser.add_argument("--strict", action="store_true")
    args = parser.parse_args()
    result = scan(args.folder, args.out)
    print("Distinct frames", result["distinct"], "slot", result["slot"], "issues", result["violations"])
    if args.strict and result["violations"]:
        raise SystemExit(1)
