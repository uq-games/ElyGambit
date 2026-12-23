"""Read-only analysis of 1080p selection captures. Derivatives go beside the source PNGs."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from verify_showdown import require


def pixels(path):
    with Image.open(path) as photo:
        require(photo.size == (1920, 1080) and photo.format == "PNG", path)
        return np.asarray(photo.convert("RGB"), dtype=np.float32)


def luma(a):
    return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114


def gauges(a):
    # Detect the solid section of an allied health bar, not particles of the same hue.
    red, green, blue = np.moveaxis(a, -1, 0)
    mask = (green >= 148) & (green > red*1.42) & (green > blue*1.09) & (blue > 60)
    rows = {}
    for y in np.nonzero(mask.sum(axis=1) >= 70)[0]:
        for x1, x2 in np.flatnonzero(np.diff(np.pad(mask[y], (1, 1)))).reshape(-1, 2):
            if x2-x1 >= 70:
                rows.setdefault((int(x1), int(x2)), []).append(int(y))
    return [(x1, min(ys), x2, max(ys)+1) for (x1, x2), ys in rows.items() if len(ys) >= 6]


def ring(data, x, y, inner, outer):
    # Use the brightest sample of each ray. Clockwise, starting above the badge.
    angles = (np.arange(360) + .5) * np.pi / 180
    radii = np.arange(inner, outer + 1)[:, None]
    cols = (x + radii*np.sin(angles)).astype(int)
    rows = (y - radii*np.cos(angles)).astype(int)
    return luma(data[rows, cols]).max(axis=0)


def hold_sample(data, x, level):
    active = ring(data, x-187, 594, 34, 43) > 220
    mismatch = np.count_nonzero(active != (np.arange(360)+.5 < level*360))
    return dict(target=level, coverage=round(float(active.mean()), 4), wrong_degrees=int(mismatch))


def pulse_sample(data):
    # Shortcuts in this fixture occupy the first slot for rewards, third for routes.
    return [round(float(ring(data, 1865, y, 31, 35).mean()), 2) for y in (219, 287, 351)]


def regressions(report):
    errors = []
    summary = report["summary"]
    if summary["shots"] != 100 or summary["above_gauges"] != 95 or summary["smallest_clearance"] < 0:
        errors.append("The impression or its terminals can intersect a level badge")
    if summary["pairs"] != 190 or summary["similar_90"]:
        errors.append("Similar central impressions")
    cards = report["cards"]
    if set(cards) != {"Kindred", "LastBanquet", "OriginFlower", "Unity"}:
        errors.append("Missing selection flash")
    for name, card in cards.items():
        if (card["flash_face"]["white"] - card["selected_face"]["white"] > 1900 or
                card["flash_lower"]["mean"] > 90):
            errors.append(f"Veiling glare on portrait or label: {name}")
        if (card["portrait_sides"]["bright"] or card["portrait_right"]["bright"] or
                card["head_margin"]["bright"] > 24):
            errors.append(f"Portrait exceeds reserved space: {name}")
    icons, holds = report["icon_pulse"], report["holds"]
    if len(icons) != 20 or set(holds) != set(icons) - {"Story", "Reverie"}:
        errors.append("Missing reward interactions")
    for name, seq in holds.items():
        if (len(seq) != 5 or any(row["wrong_degrees"] > 27 for row in seq) or
                any(a["coverage"] >= b["coverage"] for a, b in zip(seq, seq[1:]))):
            errors.append(f"Incorrect clockwise fill: {name}")
    for name, seq in icons.items():
        index = 2 if name in {"OriginFlower", "Unity", "Story"} else 0
        if len(seq) != 5 or any(len(row) != 3 for row in seq):
            errors.append(f"Missing pulse frames: {name}")
            continue
        # The outer halo expands beyond radius 30 only during the middle of the bounce.
        if seq[2][index] < max(seq[0][index], seq[-1][index]) + 15:
            errors.append(f"Missing pulse on new shortcut: {name}")
        if any(max(values) - min(values) > 10 for i, values in enumerate(zip(*seq)) if i < index):
            errors.append(f"A previous shortcut pulsed again: {name}")
    return errors


def measure_card(path, key, x):
    flash = pixels(path / f"Flash_{key}_03.png")
    selected = pixels(path / f"Selected_{key}_05.png")
    areas = dict(flash_face=(x-215, 270, x+215, 450), flash_lower=(x-148, 850, x+146, 878),
                 selected_face=(x-215, 270, x+215, 450),
                 portrait_sides=(x-270, 220, x-259, 541), portrait_right=(x+259, 220, x+270, 541),
                 head_margin=(x-124, 148, x+112, 165))
    evidence = {}
    for name, (left, top, right, bottom) in areas.items():
        data = luma((flash if name.startswith("flash") else selected)[top:bottom, left:right])
        evidence[name] = dict(mean=round(float(data.mean()), 2), bright=int((data > 127).sum()),
                              white=int((data >= 240).sum()), rect=[left, top, right, bottom])
    return evidence


def measure(path, y):
    x = 960
    meta = json.loads((path / "signets.json").read_text("utf8"))
    keys = sorted(k[8:] for k in meta["samples"] if k.startswith("Imprint_"))
    require(len(set(keys)) == 20, "Missing impression sequences")
    frames, seals = {}, []
    holds, pulses = {}, {}
    centers = dict(Kindred=984, LastBanquet=984, OriginFlower=396, Unity=1548)
    w, h = 260, 268
    proof = Image.new("RGB", (w*5, h*4), "#101420")
    draw = ImageDraw.Draw(proof)
    font = ImageFont.truetype("consola.ttf", 17)
    for index, name in enumerate(keys):
        levels = meta["progress"].get("Hold_" + name)
        if levels:
            holds[name] = [hold_sample(pixels(path / f"Hold_{name}_{i:02d}.png"), centers.get(name, 984), level)
                           for i, level in enumerate(levels, start=1)]
        pulses[name] = []
        for seq in range(1, 6):
            file = path / f"Imprint_{name}_{seq:02d}.png"
            data = pixels(file)
            pulses[name].append(pulse_sample(data))
            bars = gauges(data)
            # A 230 x 154 px envelope surrounds the outside of the four gold terminals.
            # Allow extra space at the left of the fill for the level lozenge.
            same = [(start, top) for start, top, end, _ in bars if start-40 < x+115 and end+5 > x-115]
            gap = min((top-14-(y+77) for _, top in same), default=None)
            require(bars or name == "OriginFlower", file)  # fusion returns the reward to the hand
            frames[file.stem] = dict(gauges=bars, clearance_px=gap)
            if seq != 3:
                continue
            seals.append(luma(data[y-47:y+47, x-72:x+72]).ravel())
            i, j = (index % 5)*w, (index // 5)*h
            proof.paste(Image.fromarray(data[y-120:y+120, x-130:x+130].astype(np.uint8)), (i, j))
            draw.text((i+6, j+242), name, font=font, fill="#FFD4AA")
    proof.save(path / "PrintProof.png")
    correlations = np.corrcoef(np.asarray(seals))[np.tril_indices(len(seals), -1)]
    require(len(correlations) == 190 and np.isfinite(correlations).all(), "Invalid central seal samples")
    gap = [v["clearance_px"] for v in frames.values() if v["clearance_px"] is not None]
    summary = dict(center=[x, y], pairs=len(correlations), similar_90=int((correlations >= .9).sum()),
                   max_corr=round(float(correlations.max()), 4), median_corr=round(float(np.median(correlations)), 4),
                   shots=len(frames), above_gauges=len(gap), overlap_risk=sum(n < 0 for n in gap),
                   smallest_clearance=min(gap))
    cards = {k: measure_card(path, k, pos) for k, pos in centers.items()}
    report = dict(summary=summary, frames=frames, cards=cards, holds=holds, icon_pulse=pulses)
    report["regressions"] = regressions(report)
    (path / "SealReview.json").write_text(json.dumps(report, indent=2)+"\n", "utf8")
    print(path, summary)
    for name, data in cards.items():
        print(name, "face", data["flash_face"]["white"], "caption", data["flash_lower"]["mean"],
              "left", data["portrait_sides"]["bright"], "right", data["portrait_right"]["bright"])
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--center-y", type=int, required=True, help="Projected centre of the floor seal in the 1080p frame.")
    parser.add_argument("--strict", action="store_true", help="Reject known 1080p selection regressions.")
    args = parser.parse_args()
    result = measure(args.folder, args.center_y)
    if args.strict:
        require(not result["regressions"], result["regressions"])

