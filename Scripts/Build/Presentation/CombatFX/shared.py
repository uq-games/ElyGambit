"""Associate the non-hero cue catalogue with rendered 1080p PIE observations."""
import argparse
from pathlib import Path
import json
import re
from hashlib import sha256
import numpy as np
from PIL import Image
from evidence import trace
from audit import HERE, check, read


def expected(cues):
    return {k.removeprefix("GameplayCue."): (v["appearance"], v["appearance"]["system"]["refPath"].split(".")[-1])
            for k,v in cues.items() if k.startswith(("GameplayCue.Combat.","GameplayCue.Board.","GameplayCue.Monster."))
            and k != "GameplayCue.Combat.Death"}


def highlights(scene, samples):
    # In the fixed six-unit scene the baseline board and Eden's costume have linear
    # separation from the lit strokes. Keep all measurements in captured RGB bytes.
    result = {}
    for key, group in samples.items():
        if key.endswith(("_Projectile","_Eye_Blast","_Hit_Kill")):
            continue
        row = []
        for item in group["samples"].values():
            x = round(item["x"])
            if not item["active"] or x < 170 or x > 1750:
                row.append(None)
                continue
            with Image.open(scene/item["file"]) as source:
                check(source.size == (1920,1080), "Expected 1080p for " + key)
                pixels = np.asarray(source.crop((x-170,453,x+170,635)).convert("RGB"))
            bright = pixels.max(axis=2) > 218
            blue = (pixels[:,:,2] > 218) & (pixels[:,:,1] > 140)
            _, col = np.nonzero(bright)
            width = int(col.max()-col.min()+1) if len(col) else 0
            row.append([int(bright.sum()), int(blue.sum()), int((pixels.min(axis=2)>=248).sum()), width])
        result[key] = row
    return result


def collect(folder, strict=False):
    scene = folder/"Shared"
    shots = read(scene/"Details/exposures.json")
    sheets = read(scene/"Sheets/frames.json")["samples"]
    cues = read(HERE.parent/"Cues.json")
    specs = expected(cues)
    log = (scene/"automation.log").read_text("utf8", errors="ignore")
    launches = trace(log, specs)
    check(len(specs) >= 20 and set(launches)==set(specs), "Unseen cue "+str(set(specs)-set(launches)))
    check(set(shots)==set(sheets) and len(shots)==len(specs), "Missing series or contact sheet")
    check(f"REVIEW=checked set=Shared captures={5*len(shots)} groups={len(shots)}" in log,"Incomplete probe")
    check(not re.search("texture streaming pool over budget|fatal error|ensure condition failed", log, re.I),"Shared diagnostics")
    report={}
    for name,(app,ns) in specs.items():
        k="Shared_"+name.replace(".","_")
        frames=shots[k]["samples"]
        check(len(sheets[k]) == len(frames) == 5, "Need 5 frames " + name)
        active = []
        for (idx,shot),entry in zip(sorted(frames.items()),sheets[k]):
            check(shot["file"]==entry["file"]==f"{k}_{idx}.png" and
                  sha256((scene/shot["file"]).read_bytes()).hexdigest()==entry["sha256"]==shot["sha256"], "Altered frame")
            if shot["active"]:
                active.append(round(shot["age"],4))
        report[name] = dict(system=ns,starts=len(launches[name]),live=active,
                            peak_white_pct=max(x["white_pct"] for x in frames.values()))
        print(name, ns, len(launches[name]), active)
    series = highlights(scene, shots)
    (folder/"Highlights.json").write_text(json.dumps(series, indent=2)+"\n","utf8")
    if strict:
        for key, row in series.items():
            if key == "Shared_Board_Spawn":  # The onset includes a different model, Elysia.
                continue
            check(sum(bool(shot and shot[0] >= 25 and shot[3] >= 40) for shot in row) >= 2,
                  "No sustained lit contour for " + key)
        check(len(launches["Combat.Hit.Generic"]) == 4 and len(launches["Combat.Hit.Crit"]) == 1,
              "Strike, two orb collisions and one field pulse must not double-play the critical")
        check(max(shot[2] for shot in series["Shared_Combat_Hit_Crit"] if shot)<200,
              "White out in heavy impact")
    (folder/"Shared.json").write_text(json.dumps(report,indent=2)+"\n","utf8")
    return report


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("folder",type=Path)
    p.add_argument("--strict",action="store_true")
    args=p.parse_args()
    collect(args.folder, args.strict)

