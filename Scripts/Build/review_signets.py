"""Native pixel crops for signet shot review, with original files and Slate frame numbers."""
import argparse
from hashlib import sha256
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont


def roi(name):
    group, sign = name.split("_", 1)
    if group in {"Idle", "Hover", "Selected", "Hold", "Flash"}:
        x = {"OriginFlower": 396, "Story": 984, "Unity": 1548}.get(sign, 984)
        return {"Inspect": (x-306, 96, x+306, 936), "Details": (x-279, 512, x+279, 916)}
    if group == "Imprint":
        return {"Inspect": (715, 264, 1205, 740), "Details": (1776, 145, 1920, 470)}
    if sign.startswith("Helix"):
        return {"Inspect": (1052, 330, 1482, 706)}
    if sign in ("Salvo", "Discipline"):
        return {"Inspect": (876, 160, 1486, 610)}
    if sign in ("Wisdom", "Daybreak", "Kindred", "Switch", "Reward"):
        return {"Inspect": (547, 129, 1107, 659)}
    if sign == "Leech":
        return {"Inspect": (686, 155, 1312, 735)}
    if group == "Trigger" or sign == "Stack":
        return {"Inspect": (660, 401, 1260, 921)}
    return {"Inspect": (665, 300, 1255, 812)}


def focus(folder):
    audit = json.loads((folder / "signets.json").read_text("utf8"))
    shots = json.loads((folder / "Sheets/frames.json").read_text("utf8"))["samples"]
    font = ImageFont.truetype("consola.ttf",19)
    measures = {}
    for label, times in audit["samples"].items():
        rectangles = roi(label)
        data = []
        rows = {}
        for i, item in enumerate(shots[label]):
            file = folder / item["file"]
            assert sha256(file.read_bytes()).hexdigest() == item["sha256"]
            number = audit["present"][file.stem]["frame"]
            with Image.open(file) as full:
                for part, box in rectangles.items():
                    shot = full.crop(box).convert("RGB")
                    w, h = shot.size
                    if not i:
                        rows[part] = Image.new("RGB",(w * 5,h + 34),"#11141c")
                    row = rows[part]
                    row.paste(shot,(i * w,34))
                    caption = f"{i+1}: {times[i]:.3f} s"
                    if w > 300:
                        caption = f"{label}  {caption}  #{number}"
                    ImageDraw.Draw(row).text((i*w+7,5),caption,font=font,fill="#ffddaa")
                    if part == "Inspect":
                        l = np.asarray(shot.convert("L"))
                        data.append(dict(frame=number,high_220=int((l >= 220).sum()),white_250=int((l >= 250).sum())))
        for part, row in rows.items():
            (folder / part).mkdir(exist_ok=True)
            row.save(folder / part / (label + ".jpg"), quality=96, subsampling=0)
        measures[label] = dict(crops=rectangles, samples=data)
    (folder / "CropAudit.json").write_text(json.dumps(measures,indent=2)+"\n","utf8")
    print(folder, len(measures), "strips")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folders", nargs="+", type=Path)
    for target in parser.parse_args().folders:
        focus(target)
