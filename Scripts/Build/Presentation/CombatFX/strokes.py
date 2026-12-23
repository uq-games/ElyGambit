"""Match the solid stroke to the real, confirmed impact and its native frames."""
from hashlib import sha256
import math
import re
from audit import check


SAMPLE = re.compile(r"FX stroke=(\w+) length=([\d.]+) width=([\d.]+) board=([-\d.]+) axisZ=([-\d.]+) "
                    r"root=([-\d.]+),([-\d.]+) tip=([-\d.]+),([-\d.]+)")


def geometry(path, limit, live, after):
    frames = live + after
    check(len(live) == len(after) == 5, "Ten stroke samples " + path)
    check(all(.001 < s["cm"] <= limit+.05 and s["width"] > .001 and
              all(math.isfinite(v) for v in (*s["root"], *s["tip"])) for s in frames),
          "Out of stroke bounds " + path)
    check(live[0]["cm"] < live[-1]["cm"] and
          all(a["cm"] <= b["cm"]+.05 for a,b in zip(live, live[1:])), "Growing extent " + path)
    check(all(math.dist(s["tip"], after[0]["tip"]) < .1 and
              math.dist(s["root"], after[0]["root"]) < .1 for s in after),
          "Contact points moved " + path)
    check(after[-1]["width"] < .5 * after[0]["width"], "Afterimage not fading " + path)
    if path == "Skyfall":
        check(all(abs(s["axis_z"]+1.) < .001 and s["tip"][1] > s["root"][1] for s in frames),
              "Downward leader")
        check(all(abs(s["cm"]-limit)<.05 for s in after), "Incomplete strike")
    elif path == "Paint":
        check(all(abs(s["axis_z"]) < .001 and 0. < s["board"] < 40. for s in frames),
              "Pigment detached from floor")
    elif path == "Chord":
        check(abs(live[2]["axis_z"]) < .8 and math.dist(after[0]["root"],after[0]["tip"]) > 15.,
              "No open strings")
    else:
        raise ValueError("Unrecognised path " + path)


def review(log, captures, contacts, folder, hero, look, physical):
    path = look["shotPath"]
    impact = f"{folder.name}_{hero}_Contact"
    prefix = f"{folder.name}_{hero}_Projectile"
    times = re.findall(rf"FX contact={hero}_Contact t=([\d.]+) hold=([\d.]+)", log)
    started = re.search(rf"FX start={hero}\.Projectile t=([\d.]+) ", log)
    check(len(times)==1 and started and abs(float(times[0][1])-look["contactHold"])<.001,
          "Missing impact receipt " + hero)
    lag = float(times[0][0])-float(started[1])
    check(.28 < lag < .33, f"{hero} did not land at the actual shot deadline {lag}")
    records = {}
    for file, *parts in SAMPLE.findall(log):
        if not file.startswith((impact+"_",prefix+"_")):
            continue
        check(file not in records, "Duplicate stroke " + file)
        length,width,height,z,x,y,u,v = map(float, parts)
        records[file] = dict(cm=length,width=width,board=height,axis_z=z,root=(x,y),tip=(u,v))
    stamps = re.findall(rf"FX stamp={hero}_Contact asset=(\w+) elevation=([-\d.]+)", log)
    check(len(stamps)==1 and stamps[0][0]==look["contactSystem"]["refPath"].split(".")[-1] and
          0 < float(stamps[0][1]) <= 12, "Missing or ungrounded response " + hero)
    exposures = captures[impact]["samples"]
    frames = [f"{impact}_{i:02d}" for i in range(1,6)]
    check(len(exposures)==len(contacts[impact])==5 and len(records)==10, "Incomplete stroke " + hero)
    previous = 0.
    hashes = set()
    for i, item in enumerate(contacts[impact],1):
        shot = exposures[f"{i:02d}"]
        check(shot["active"] and previous < shot["age"] < look["contactHold"] and
              item["file"] == shot["file"] == frames[i-1]+".png", "Contact timing " + hero)
        previous = shot["age"]
        digest = sha256((folder/shot["file"]).read_bytes()).hexdigest()
        check(digest == shot["sha256"] == item["sha256"], "Contact changed " + hero)
        hashes.add(digest)
    check(len(hashes)==5, "Stale contact " + hero)
    geometry(path, look["spanLimit"], [records[f"{prefix}_{i:02d}"] for i in range(1,6)],
             [records[s] for s in frames])
    return dict(path=path, response=stamps[0][0], height_cm=float(stamps[0][1]), receipt_s=round(lag,4), shots=records, solid=physical(log, frames, look))
