"""Reproducible full-size A/B crops and local detail measurements. Originals stay untouched."""
from pathlib import Path
from PIL import Image
import numpy as np
import argparse
import json
import csv

# One camera and seed across captures. Metrics diagnose texture sampling, not visual acceptance.
ROIS = {
    "Inspector eyes": ("Inspect", (171, 55, 273, 100)),
    "Inspector art": ("Inspect", (34, 30, 384, 226)),
    "Card hair": ("HandHover", (970, 711, 1094, 865)),
    "Card full": ("HandHover", (905, 690, 1161, 967)),
    "Top-left frame": ("Shop", (349, 79, 406, 135)),
    "Badge and border": ("Shop", (350, 80, 618, 132)),
    "Shop art": ("Shop", (389, 137, 582, 366)),
    "Refresh": ("Shop", (1521, 389, 1568, 421)),
    "Start battle": ("HUD", (1716, 835, 1896, 890)),
    "Currency": ("HUD", (1786, 943, 1828, 989)),
    "Kevin eyes": ("Reward2", (944, 200, 1052, 302)),
    "Kevin armor": ("Reward2", (913, 304, 1124, 483)),
    "Decimation": ("Reward2", (184, 571, 247, 641)),
    "Reward crest": ("Reward2", (39, 24, 125, 92)),
    "Origin flower": ("Routes", (257, 190, 568, 475)),
    "Unity": ("Routes", (1328, 190, 1780, 510)),
}


def detail(roi):
    gray = np.asarray(roi.convert("L")).astype(np.float32)
    inner = gray[1:-1, 1:-1]
    values = gray[:-2, 1:-1] + gray[2:, 1:-1] + gray[1:-1, 2:] + gray[1:-1, :-2] - 4 * inner
    return round(float(values.std()), 2)


def measure(folders, output):
    output.mkdir(exist_ok=True, parents=True)
    entries = []
    for name, (scene, rect) in ROIS.items():
        blocks = []
        for folder in folders:
            if scene in ("Reward2", "Routes"):
                folder = folder.parent / ("AfterD" if folder.name == "BoardH" else "Campaign")
            files = sorted(folder.glob(f"Textures_{scene}_??.png"))
            if not files:
                original = {"HUD": "Preparation", "Reward2": "RewardHold2"}.get(scene, scene)
                files = [folder / (original + ".png")]
            values = []
            for i, file in enumerate(files):
                with Image.open(file) as img:
                    if img.size != (1920, 1080):
                        raise ValueError(file)
                    roi = img.crop(rect).convert("RGB")
                    values.append(detail(roi))
                    if i == min(4, len(files) - 1):
                        blocks.append(roi)
            entries.append(dict(name=name, scene=scene, roi=rect, folder=str(folder), laplacian=values,
                                median=round(float(np.median(values)), 2)))
        w, h = blocks[0].size
        comparison = Image.new("RGB", (len(folders)*w, h))
        for i, frame in enumerate(blocks):
            comparison.paste(frame, (i*w, 0))
        comparison.save(output/(name.replace(" ", "_")+".png"))
        print(name, [r["median"] for r in entries[-len(folders):]])
    (output / "detail.json").write_text(json.dumps(entries, indent=2, ensure_ascii=False)+"\n", "utf8")
    with (output / "detail.csv").open("w", encoding="utf-8-sig", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(entries[0]))
        writer.writeheader()
        writer.writerows(entries)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("folders", nargs="+", type=Path)
    args = parser.parse_args()
    measure(args.folders, args.output)
