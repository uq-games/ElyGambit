"""Measure the visible edges of Corruption and crystal seed warnings on native, unmarked PIE frames.

Take the centre target (stationary for the duration of the cue) and sample both
sides at its projected screen row. Diameter comes from the material's bright
rim, not the component transform. The projection in the event log is the
reference only. No rescaled/recompressed images are accepted.
"""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
import json
import re

import numpy as np
from PIL import Image

from audit import check, read

ZONE = re.compile(r"FX radius=Corruption\.(Pulse|Mimic|Spread) cells=([\d.]+) x=([\d.]+) y=([\d.]+) diameter=([\d.]+)")


def edges(rgb, x, y, cue):
    x, y = round(x), round(y)
    stripe = rgb[y-4:y+5, x-184:x+184, :3]
    check(stripe.shape == (9,368,3), "Marker outside viewport")
    r,g,b = np.median(stripe, axis=0).T.astype(float)
    if cue == "Pulse":
        lit = (r>228) & (b>151) & (r>g+90) & (b>g+55)
    elif cue in ("Spread", "Flower"):
        lit = (r>220) & (g>140) & (b>108) & (r>b+44) & (g>b+9)
    elif cue == "Mimic":
        lit = (r>207) & (b>203) & (b>g+37) & (r>g+36)
    else:
        raise ValueError(cue)
    # Scan inward from empty board. A lone specular highlight is not the rim.
    offset = np.arange(len(r)) + .5 - 184
    def side(sign):
        steps = sorted([sign*z for z in offset[lit] if sign*z>41.],reverse=True)
        for i in range(len(steps)-1):
            if steps[i]-steps[i+1] <= 1.1:
                start = i
                while i+1<len(steps) and steps[i]-steps[i+1] <= 1.1 and i < start+5:
                    i+=1
                return (steps[start]+steps[i])*.5
        raise ValueError("Missing paired rim pixels for " + cue + " at " + str((x,y,sign)))
    return side(-1),side(1)


def report(directory, strict):
    out = []
    for scene in ("Abyss","Enrage","Mirror","Shared"):
        folder = directory/scene
        captures = read(folder/"Details/exposures.json")
        log = (folder/"automation.log").read_text("utf8",errors="replace")
        references = ZONE.findall(log)
        if scene == "Shared":
            seeds = re.findall(r"FX seed x=([\d.]+) y=([\d.]+) diameter=([\d.]+)", log)
            check(len(seeds) == 1, "Missing or duplicated flower projection")
            references = [("Flower", "1", *seeds[0])]
        for cue in (("Flower",) if scene == "Shared" else ("Pulse","Spread","Mimic")):
            group = "Shared_Monster_Flower_Seed" if cue == "Flower" else f"{scene}_Corruption_{cue}"
            refs = [list(map(float,fields[1:])) for fields in references if fields[0] == cue]
            check(refs, "No independent reference projection " + group)
            cells, x, y, target = min(refs,key=lambda r:abs(r[1]-960))
            check(abs(x-960)<1 and target>100, "Stage camera changed " + group)
            frames = []
            for item in captures[group]["samples"].values():
                path = folder/item["file"]
                check(sha256(path.read_bytes()).hexdigest()==item["sha256"],"Image changed " + str(path))
                with Image.open(path) as source:
                    check(source.size==(1920,1080),"Unexpected capture size")
                    a,b = edges(np.asarray(source.convert("RGB")), x, y, cue)
                frames.append(dict(file=item["file"],left=a,right=b,diameter=a+b,
                                   error_pct=round(100*((a+b)/target-1.),2)))
            check(len(frames)==5, "Expected five exposures " + group)
            worst = max(abs(f["error_pct"]) for f in frames)
            out.append(dict(group=group,cells=cells,x=x,y=y,target_px=target,frames=frames,worst_abs_pct=worst))
            widths = ",".join(f'{i["diameter"]:g}' for i in frames)
            print(f"{group}: projected {target:g}, observed {widths} px, max error {worst:g}%")
    (directory/"Radii.json").write_text(json.dumps(out,indent=2)+"\n","utf8")
    if strict:
        check(all(group["worst_abs_pct"]<5 and
                  all(abs(i["left"]-i["right"])<6 for i in group["frames"]) for group in out),
              "Visual marker and projected gameplay reference differ (see Radii.json)")


if __name__=="__main__":
    parser=ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--strict",action="store_true")
    args=parser.parse_args()
    report(args.folder,args.strict)
