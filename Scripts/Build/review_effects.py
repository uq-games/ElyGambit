"""Group native PIE effect frames by gameplay cue and show the projected area at a fixed zoom."""
from argparse import ArgumentParser
from collections import defaultdict
from hashlib import sha256
from pathlib import Path
import json
import re
import numpy as np
from PIL import Image, ImageDraw, ImageFont

SAMPLE = re.compile(r"FX sample=([\w-]+)_(\d\d) age=([\d.]+) active=(\d) x=([-.\d]+) y=([-.\d]+)")


def report(folder, output, side, thumb, require, match):
    data = defaultdict(dict)
    log = (folder / "automation.log").read_text("utf8", errors="replace")
    for key, i, age, active, x, y in SAMPLE.findall(log):
        data[key][i] = dict(age=float(age), active=int(active), x=float(x), y=float(y))
    if not data:
        raise ValueError(f"No live effect samples in {folder}")
    base = folder / output
    base.mkdir(exist_ok=True)
    summary = {}
    font = ImageFont.truetype("C:/Windows/Fonts/consola.ttf", 16)
    for key, sequence in data.items():
        if match and not re.search(match, key):
            continue
        if sorted(sequence) != ["01","02","03","04","05"]:
            if require:
                raise ValueError(f"Sample set incomplete: {key}")
            continue
        centers = [(q["x"], q["y"]) for q in sequence.values() if q["active"] and 0 <= q["x"] < 1920 and 0 <= q["y"] < 1080]
        if not centers:
            centers = [(960, 540)]
        x, y = zip(*centers)
        box = int(min(1000, max(side, max(x)-min(x)+300, max(y)-min(y)+300)))
        left = int(np.clip((min(x)+max(x)-box)*.5, 0, 1920-box))
        top = int(np.clip((min(y)+max(y)-box)*.5, 0, 1080-box))
        region = (left, top, left+box, top+box)
        strip = Image.new("RGB", (thumb*5, thumb+55), "#10141d")
        draw = ImageDraw.Draw(strip)
        draw.text((7,3), f"{key}    {box} px    {left},{top}", fill="#79c8e0", font=font)
        for j, (i, item) in enumerate(sorted(sequence.items())):
            file = folder / f"{key}_{i}.png"
            with Image.open(file) as image:
                if image.size != (1920,1080):
                    raise ValueError(f"Wrong viewport: {file}")
                roi = image.convert("RGB").crop(region)
                pixels = np.asarray(roi)
                is_white = pixels.min(axis=2) >= 248
                item.update(file=file.name, sha256=sha256(file.read_bytes()).hexdigest(),
                            peak_white=int(is_white.sum()), white_pct=round(100*is_white.mean(),4),
                            largest_white_row=int(is_white.sum(axis=1).max()))
                strip.paste(roi.resize((thumb, thumb), Image.Resampling.LANCZOS), (thumb*j,25))
            draw.text((thumb*j+7, thumb+30), f"{int(item['age']*1000):4} ms   {100*is_white.mean():.2f}% white",
                      font=font, fill="#f5d7b0" if item["active"] else "#bcaccb")
        if len({m['sha256'] for m in sequence.values()}) != 5:
            raise ValueError(f"Repeated samples: {key}")
        strip.save(base / f"{key}.jpg", quality=96, subsampling=0)
        summary[key] = dict(crop=region, samples=sequence)
    names = list(summary)
    for offset in range(0, len(names), 4):
        subset = names[offset:offset+4]
        sheet = Image.new("RGB", (thumb*5, len(subset)*(thumb+55)), "#10141d")
        for j,key in enumerate(subset):
            with Image.open(base / f"{key}.jpg") as strip:
                sheet.paste(strip,(0, j*(thumb+55)))
        sheet.save(base / f"Page{offset//4+1:02}.jpg", quality=96, subsampling=0)
    (base / "exposures.json").write_text(json.dumps(summary, indent=2)+"\n",encoding="utf8")
    print(folder.name, len(summary), "bursts", 5*len(summary), "frames")


if __name__ == "__main__":
    parser = ArgumentParser()
    parser.add_argument("folder",type=Path)
    parser.add_argument("--label",default="Details")
    parser.add_argument("--side",type=int,default=400)
    parser.add_argument("--width",type=int,default=300)
    parser.add_argument("--strict",action="store_true")
    parser.add_argument("--inspect",help="Study a subset by filename pattern without certifying a full run")
    args=parser.parse_args()
    if args.inspect and (args.strict or args.label=="Details"):
        parser.error("Choose a separate label and omit --strict for partial studies")
    report(args.folder,args.label,args.side,args.width,args.strict,args.inspect)

