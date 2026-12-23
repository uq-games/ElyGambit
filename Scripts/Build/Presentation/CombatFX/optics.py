"""Compare card-sized fire concentration and late T3 exposures on the unmodified PIE images."""
import argparse
from pathlib import Path
import json
import numpy as np
from PIL import Image

from audit import check,read


def fire(path, sample):
    x,y = round(sample["x"]),round(sample["y"])
    check(sample["active"] and 43<=x<=1920-43 and 46<=y<=1080-46,"No sample at cue centre")
    with Image.open(path) as image:
        check(image.size==(1920,1080),"Not full HD")
        crop=image.convert("RGB").crop((x-43,y-46,x+43,y+46))
        r,g,b=np.asarray(crop,dtype=float).transpose(2,0,1)
    return round(float(100*((r>193)&(r>1.28*g)&(r>1.77*b)).mean()),2)


def warmth(folder, group):
    samples=read(folder/"Details/exposures.json")["Prism_VillV_"+group]["samples"]
    result=[]
    for i in sorted(samples):
        shot=samples[i]
        x,y=round(shot['x']), round(shot['y'])
        check(shot["active"] and 90 <= x <= 1830 and 95 <= y <= 985, "Missing ignition projection")
        with Image.open(folder/shot['file']) as image:
            check(image.size==(1920,1080), "Not full HD")
            rgb=np.asarray(image.convert("RGB").crop((x-90, y-95, x+90, y+95)))
            result.append(round(float(100*(rgb.min(axis=2)>=193).mean()),2))
    return result


def verdict(path):
    # In this fixed 1080p scene, the pink 124 is already airborne at the first
    # heavy peak. Compare its surviving glyph fill with its own next exposure.
    # Ignore isolated petals, the thin horizon and the overhead stage strip.
    area=[]
    for i in (1,2):
        with Image.open(path/f"Prism_Aponia_Verdict_0{i}.png") as shot:
            check(shot.size==(1920,1080), "Unexpected verdict framing")
            crop=shot.convert("RGB").crop((568,105,877,248))
            r,g,b=np.asarray(crop,dtype=int).transpose(2,0,1)
            ink=(r>221)&(g>139)&(g<202)&(b>179)&(r>g+35)&(b>g+18)
            area.append(int(ink[:,ink.sum(axis=0)>7].sum()))
    return dict(pink_fill_px=area, ratio=round(area[0]/max(1,area[1]),4))


def analyze(path,strict):
    source=path/"Ocean"
    shots=read(source/"Details/exposures.json")
    def samples(name):
        group=shots["Ocean_"+name]["samples"]
        check(len(group)==5,name)
        return [group[i] for i in sorted(group)]
    fire_stats={k:[fire(source/s['file'],s) for s in samples(k)]
                  for k in ['CollapsedHua_Ultimate','CollapsedHua_Impact']}
    after={}
    for name,cue,life in [('GriseoAdult_Aura','GriseoAdult_Knight',1.03),('CollapsedHua_Shield','CollapsedHua_Impact',1.6)]:
        a,b=samples(name),samples(cue)
        same=sum(s['sha256']==t['sha256'] for s,t in zip(a,b))
        late=sum(1 for s in a if s['active'] and s['age']>life)
        after[name]=dict(identical_to_concurrent_shot=same,live_after_threshold=late,threshold_s=life)
    warm={k:warmth(path/"Prism",k) for k in ("Ultimate","Detonation")}
    coverage=verdict(path/"Prism")
    report=dict(orange_core_pct=fire_stats,late_samples=after,hot_area_pct=warm,verdict=coverage)
    print(json.dumps(report))
    (path/"Flame.json").write_text(json.dumps(report,indent=2)+"\n","utf8")
    if strict:
        check(coverage["pink_fill_px"][1]>1800 and coverage["ratio"]>.90,
              "Verdict obscures the prior pink damage label or the scene changed")
        check(max(warm["Ultimate"])<10., "Ignition hides the rider")
        check(max(fire_stats["CollapsedHua_Ultimate"])<40 and max(fire_stats["CollapsedHua_Impact"])<60,
              "Fire accumulated on the centre of the figure")
        for name, result in after.items():
            check(result["identical_to_concurrent_shot"]<2 and result["live_after_threshold"]>=2,
                  "No isolated late marker " + name)


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("pass_folder",type=Path)
    p.add_argument("--strict",action="store_true")
    args=p.parse_args()
    analyze(args.pass_folder,args.strict)
