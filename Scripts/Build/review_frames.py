"""Assemble numbered native PIE samples. Source PNGs are never overwritten or retouched."""
import argparse
from collections import defaultdict
from hashlib import sha256
from pathlib import Path
import json
import re

import numpy as np
from PIL import Image, ImageDraw, ImageFont


def build(folder, crop, width, label):
    groups = defaultdict(list)
    for f in sorted(folder.glob("*.png")):
        match = re.fullmatch(r"(.+)_([0-9]{2})", f.stem)
        if match:
            groups[match[1]].append(f)
    if not groups:
        raise ValueError(f"{folder}: no numbered samples")
    out = folder / label
    out.mkdir(exist_ok=True)
    rows = {}
    fonts = Path("C:/Windows/Fonts")
    font = ImageFont.truetype(str(fonts / "consola.ttf"), 16) if fonts.exists() else ImageFont.load_default()
    for key, files in groups.items():
        if not 4 <= len(files) <= 6:
            raise ValueError(f"{key}: expected four to six frames, got {len(files)}")
        columns = 3 if len(files) > 4 else 2
        height = round(width * (crop[3] - crop[1]) / (crop[2] - crop[0]))
        sheet = Image.new("RGB", (columns * width, 2 * (height + 26)), "#11141c")
        draw = ImageDraw.Draw(sheet)
        entries = []
        for i, f in enumerate(files):
            data = sha256(f.read_bytes()).hexdigest()
            with Image.open(f) as image:
                if image.size != (1920, 1080):
                    raise ValueError(f"{f}: {image.size}")
                roi = image.crop(crop).convert("RGB")
                a = np.asarray(roi)
                gray = np.asarray(roi.convert("L"))
                entries.append(dict(file=f.name, sha256=data, luma=round(float(gray.mean()), 3),
                                    white_pct=round(float((a.min(axis=2) >= 247).mean() * 100), 4)))
                x, y = i % columns * width, i // columns * (height + 26)
                sheet.paste(roi.resize((width, height), Image.Resampling.LANCZOS), (x, y))
                caption = f.stem
                if draw.textlength(caption, font=font) > width - 16:
                    caption = caption.split("_", 1)[-1]
                if draw.textlength(caption, font=font) > width - 16:
                    caption = caption.rsplit("_", 1)[-1]
                draw.text((x+8, y+height+4), caption, fill="#f7d9ac", font=font)
        if len({entry["sha256"] for entry in entries}) != len(files):
            raise ValueError(f"{key}: repeated source frame")
        sheet.save(out / (key + ".jpg"), quality=95, subsampling=0)
        rows[key] = entries
    (out / "frames.json").write_text(json.dumps(dict(crop=crop, samples=rows), indent=2), encoding="utf8")
    print(out, len(rows), "series", sum(map(len, rows.values())), "samples")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--crop", type=int, nargs=4, default=(0, 0, 1920, 1080))
    parser.add_argument("--width", type=int, default=640)
    parser.add_argument("--label", default="Sheets")
    args = parser.parse_args()
    build(args.folder, args.crop, args.width, args.label)
