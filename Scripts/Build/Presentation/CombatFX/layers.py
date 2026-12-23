"""Match simulated Niagara attributes with the design and the cooked-source assets."""
from argparse import ArgumentParser
from pathlib import Path
import json
import re
from audit import HERE,read,check

LINE=re.compile(r"FX probe=(\w+) layer=(\w+) frame=(\d+) n=(\d+) width=([\S]+) height=([\S]+) age=([\S]+) axis=([\S]+) facing=([\S]+)")
FLIGHT=re.compile(r"FX particle=(\w+)_03 layer=(\w+) count=(\d+) size=([\d.]+)x([\d.]+) age=([-\d.]+) .*? dot=([-\d.]+)")

def compare(layer,row):
    issues=[]
    if row["n"]!=layer["count"]:
        issues.append("count")
    if not 0.<row["age"]<1.:
        issues.append("lifetime")
    if layer["material"] in ("Prism","Motes","Conductor","StarSea"):
        if not abs(layer["units"]-row["width"])<.1:
            issues.append("width")
        if layer["material"]!="Conductor" and not abs(layer["units"]-row["height"])<.1:
            issues.append("height")
    if (layer.get("flight") or layer.get("floor")) and not abs(1.-row["axis"])<.001:
        issues.append("axis")
    if layer.get("floor") and not abs(1.-row["facing"])<.001:
        issues.append("facing")
    return issues


def compare_live(folder,manifest):
    expected={key:{layer["name"]:layer for layer in info["layers"] if layer.get("flight")}
              for key,info in manifest.items() if any(layer.get("flight") for layer in info["layers"])}
    seen={}
    for scene in ("Shared","Forge","Prism","Ocean","Canvas","Enrage","Abyss","Mirror"):
        log=(folder/scene/"automation.log").read_text("utf8",errors="replace")
        for shot,name,n,w,h,age,dot in FLIGHT.findall(log):
            cue=shot.removeprefix(scene+"_").replace("_",".")
            if cue not in expected or name not in expected[cue]: continue
            template=expected[cue][name]
            check(int(n)==template["count"] and abs(float(w)-template["units"])<.1 and
                  abs(float(h)-template["units"])<.1 and 0<float(age)<1 and .94<float(dot)<=1.001,
                  f"Invalid live flight layer {shot}.{name}: {n}, {w}x{h}, {age}, {dot}")
            observed=seen.setdefault(cue,{}).setdefault(scene,{})
            check(name not in observed,"Duplicate live launch layer "+shot+"."+name)
            observed[name]=dict(age=float(age),dot=float(dot),size=float(w))
    check(set(expected)==set(seen),f"Missing in-flight readings: {sorted(set(expected)-set(seen))}")
    for cue,scenes in seen.items():
        for scene,layers in scenes.items():
            check(set(expected[cue])==set(layers),f"Partial in-flight reading for {cue} in {scene}")
    check(set(seen["Corruption.Basic"])=={"Abyss","Enrage","Mirror"}, "Incomplete boss launches")
    return seen

def collect(folder,strict=False,live=False):
    manifest=read(HERE/"Systems.json")
    path=folder/"Shared"/"automation.log"
    log=path.read_text("utf8",errors="replace")
    probe={}
    for name,layer,frame,n,w,h,age,axis,facing in LINE.findall(log):
        key=name+"."+layer
        check(key not in probe,"Duplicate probe "+key)
        probe[key]=dict(frame=int(frame),n=int(n),width=float(w),height=float(h),age=float(age),
                        axis=float(axis),facing=float(facing))
    expect={};bad={};ready={}
    for cue,system in manifest.items():
        name=system["package"].split("/")[-1]
        for layer in system["layers"]:
            key=name+"."+layer["name"]
            expect[key]=(cue,layer)
            problems=compare(layer,probe[key]) if key in probe else ["missing"]
            if problems:
                bad[key]=problems
                print(cue,key,','.join(problems),probe.get(key))
    extra=sorted(set(probe)-set(expect))
    result=dict(expected=len(expect),observed=len(probe),bad=bad,extra=extra,probes=probe)
    if live: result["live"]=compare_live(folder,manifest)
    (folder/"Layers.json").write_text(json.dumps(result,indent=2)+"\n","utf8")
    print("Expected",len(expect),"Observed",len(probe),"Faults",len(bad),"Extra",len(extra))
    if strict:
        check(f'FX probe systems={len(manifest)}' in log,"Missing full probe run")
        check(not bad and not extra,"Invalid CPU particle data after asset reload")
    return result


if __name__=="__main__":
    cli=ArgumentParser()
    cli.add_argument("folder",type=Path)
    cli.add_argument("--strict",action="store_true")
    cli.add_argument("--live",action="store_true")
    args=cli.parse_args()
    collect(args.folder,args.strict,args.live)

