"""Regression masks for fixed Shared and Forge shots in the rendered review."""
import argparse
from pathlib import Path
import json
from PIL import Image
import numpy as np


def region(file, box):
    with Image.open(file) as img:
        if img.size != (1920,1080):
            raise ValueError("Not the native capture: "+str(file))
        return np.asarray(img.crop(box).convert("RGB"),dtype=np.int32).transpose(2,0,1)


def sample_health(file):
    # Absolute bar position in Shared, before and after a single 42 HP critical.
    r,g,b=region(file,(915,422,1004,426))
    green=(g>142)&(g>r*1.17)&(b>91)&(g>b*.94)
    return round(float(np.sum(green,axis=1).mean()),2)


def sample_far_meter(file):
    r,g,b=region(file,(924,187,1002,191))
    red=(r>128)&(g<99)&(b<88)&(r>1.7*g)
    return round(float(np.sum(red,axis=1).mean()),2)


def received(file):
    # The two flanking allies are valid *wrong* recipients. Search across all
    # three rather than clipping to the centre and rewarding an empty frame.
    r,g,b=region(file,(435,224,1485,462))
    v,u=np.where((r>229)&(g>89)&(g<146)&(b<113)&(r>g+93))
    return dict(area=len(u),x=round(float(np.mean(u))+435,2) if len(u) else None,
                y=round(float(np.mean(v))+224,2) if len(v) else None)


def focus(file):
    # A full bar alone could mean the number moved to a different target.
    # Require the gold fill above the eye monster in both three-target casts.
    r,g,b=region(file,(809,52,1112,182))
    _,u=np.where((r>220)&(g>150)&(b<115))
    return dict(area=len(u),x=round(float(np.mean(u))+809,2) if len(u) else None)


def formation(file):
    # These two casts hit the same far, left and right targets simultaneously.
    # Reading all three catches launches that dodge one bar by hiding the next.
    r,g,b = region(file,(791,187,1134,280))
    fill = (r>128)&(g<99)&(b<88)&(r>1.7*g)
    return [float(fill[y:y+4,x:x+68].sum()/4) for x,y in ((138,0),(3,89),(273,89))]


def sample_storm(file):
    # Window inside the body, deliberately excluding the enemy health bar.
    r,g,b=region(file,(1066,296,1124,361))
    return dict(warm=round(float(((r>g*1.42)&(b<r)&(r>28)).mean()*100),1),
                green=round(float(((g>135)&(g>r*1.12)).mean()*100),1),
                dark=round(float((g<97).mean()*100),1))


def verify(record):
    if "bar" in record:
        rows=record["bar"]
        if len(rows)!=5 or min(rows)<56 or max(rows)-min(rows)>7:
            raise ValueError("Hero's health bar is hidden by the critical label: "+str(rows))
    if "received" in record:
        shots=record["received"]
        if (len(shots)!=3 or max(a["area"] for a in shots)<3800 or
                any(a["area"]<1000 or a["x"] is None or not abs(a["x"]-960.)<70. or
                    a["y"] is None or not 286.<a["y"]<408. for a in shots)):
            raise ValueError(f"Received critical no longer belongs to the centre hero: {shots}")
    if "enemy" in record:
        rows=record["enemy"]
        if len(rows)!=5 or min(rows)<56 or max(rows)-min(rows)>7:
            raise ValueError("Enemy meter obscured at the far edge: "+str(rows))
    for key in ("garden_focus","verdict_focus"):
        if key in record:
            entry=record[key]
            if entry["area"]<4200 or entry["x"] is None or not abs(entry["x"]-960.)<74.:
                raise ValueError(f"Critical shifted off the target in {key}: {entry}")
    for key in ("garden_bars","verdict_bars"):
        if key not in record:
            continue
        rows=np.asarray(record[key],dtype=float)
        if rows.shape!=(5,3) or not np.isfinite(rows).all() or np.any(rows<53) or np.any(np.ptp(rows,axis=0)>4):
            raise ValueError(f"Neighbouring meters hidden in {key}: {rows}")
    if "body" in record:
        rows=record["body"]
        if len(rows)!=5 or rows[-1]["warm"]<60:
            raise ValueError("Missing or displaced control subject")
        if sum(a["dark"]>=25 and a["green"]<53 and a["warm"]>7 for a in rows[:4])<3:
            raise ValueError("Target obscured during electrical impact: "+str(rows))
        if max(a["green"] for a in rows[:4])<8:
            raise ValueError("Lost discharge")


def collect(folder,strict=False):
    report={}
    if (folder/"Shared").exists():
        report["received"]=[received(folder/"Shared"/f"Shared_Combat_Hit_Crit_{i:02}.png") for i in range(1,4)]
        report["bar"]=[sample_health(folder/"Shared"/f"Shared_Combat_Hit_Crit_{i:02}.png") for i in range(1,6)]
    if (folder/"Forge").exists():
        report["garden_focus"]=focus(folder/"Forge"/"Forge_Mobius_Storm_01.png")
        report["garden_bars"]=[formation(folder/"Forge"/f"Forge_Mobius_Storm_{i:02}.png") for i in range(1,6)]
        report["body"]=[sample_storm(folder/"Forge"/f"Forge_Mobius_Storm_{i:02}.png") for i in range(1,6)]
    if (folder/"Prism").exists():
        report["verdict_focus"]=focus(folder/"Prism"/"Prism_Aponia_Verdict_01.png")
        report["verdict_bars"]=[formation(folder/"Prism"/f"Prism_Aponia_Verdict_{i:02}.png") for i in range(1,6)]
        report["enemy"]=[sample_far_meter(folder/"Prism"/f"Prism_Aponia_Verdict_{i:02}.png") for i in range(1,6)]
    if not report:
        raise ValueError("No captures")
    print(report)
    (folder/"Subject.json").write_text(json.dumps(report,indent=2)+"\n","utf8")
    if strict:
        if set(report)!={"bar","received","body","enemy","garden_bars","verdict_bars","garden_focus","verdict_focus"}: raise ValueError("Missing comparison scene")
        verify(report)
    return report


if __name__=="__main__":
    ap=argparse.ArgumentParser()
    ap.add_argument("folder",type=Path)
    ap.add_argument("--strict",action="store_true")
    args=ap.parse_args()
    collect(args.folder,args.strict)

