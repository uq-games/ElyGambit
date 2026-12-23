"""Join cold MCP receipts, GCN bindings, live spawn traces and native 1080p exposures."""
from argparse import ArgumentParser
from collections import defaultdict
from hashlib import sha256
from pathlib import Path
import json
import re

import strokes
from audit import HERE, read, check, mapping, evaluate


START = re.compile(r"FX start=([\w.]+) t=[\d.]+ ns=(\w+) socket=([^ ]+) gap=([\d.]+) scale=([\d.]+) .*?flight=V\((.*?)\) beam=V\((.*?)\)")


def verify_assets(folder, systems, cues):
    snapshot = evaluate(systems, cues, verify=True, full=True)
    check(snapshot == read(folder/"effects.json"), "Package contents changed after audit")
    verify = (folder/"FXsystems.txt").read_text("utf-8-sig").splitlines()
    required = [f"Verify {key} {spec['package'].split('/')[-1]} layers={len(spec['layers'])}"
                for key, spec in systems.items()]
    extra = read(HERE/"Corruption.json")
    check(set(extra) == {"NS_CorruptionDissolve", "NS_CorruptionManifest"} and
          sum(map(len, extra.values())) == 7, "Incomplete corruption templates")
    required = [f"Verify {key} emitters={len(parts)}" for key, parts in extra.items()] + required
    check(verify == required + [f"Total {len(systems)}"], "MCP verification set differs from manifest")
    stats = (folder/"FXmaterials.txt").read_text("utf-8-sig")
    records = re.findall(r"(?m)^Verify (\w+) (\d+) expressions (.+)$", stats)
    check(sorted(key for key, count, info in records) == snapshot["materials"], "Missing shader verification")
    for key, count, info in records:
        data = json.loads(info)
        check(int(count) > 0 and data["num_pixel_shader_instructions"] > 0, "Uncompiled shader "+key)
    library = read(HERE/"Flight.json")
    meshes = (folder/"FXbodies.txt").read_text("utf-8-sig").splitlines()
    expected = {f"Verify {tag} {spec['name']} {spec['triangles']} tris" for tag,spec in library.items()}
    check(len(meshes)==len(expected)+2 and re.fullmatch(r"Verify Inlay [1-9]\d* PS", meshes[0])
          and set(meshes[1:-1])==expected and meshes[-1]==f"Bodies {len(expected)}", "Missing mesh readback")
    board = (folder/"FXboard.txt").read_text("utf-8-sig").strip()
    check(re.fullmatch(r"Verify /Game/Assets/Environments/Board/Materials/M_ElysianBoardMuted [1-9]\d* PS",board),
          "Missing live board component")
    skin = (folder/"FXSerpent.txt").read_text("utf-8-sig").splitlines()
    check(len(skin) == 4, "Missing skeletal surface receipts")
    for index, atlas in enumerate(("BOSS_320_Body_Color_A", "BOSS_320_Body_Color_B", "Boss_320_weapon_Color")):
        name = f"T_{atlas}_Color"
        check(skin[index] == f"Verify MI_EG_Serpent_{index} /Game/Assets/Characters/Mobius/Textures/{name}.{name}",
              "Incorrect serpent atlas " + name)
    record = re.fullmatch(r"Verify Serpent (\d+) expressions (.+)", skin[3])
    check(record and int(record[1]) == 8 and json.loads(record[2])["num_pixel_texture_samples"] > 0 and
          json.loads(record[2])["num_pixel_shader_instructions"] > 0, "Incomplete serpent shader")
    tidal = (folder/"FXTidalBow.txt").read_text("utf-8-sig").strip()
    bow = re.fullmatch(r"Verify TidalBow 8 expressions (.+)", tidal)
    check(bow and json.loads(bow[1])["num_uv_scalars"] >= 4 and json.loads(bow[1])["num_pixel_texture_samples"] >= 2 and
          json.loads(bow[1])["num_pixel_shader_instructions"] > 0, "Incomplete bow UVs")
    return {k:v for k,v in snapshot.items() if k != "sha256"}


def trace(log, expectations):
    spawns = defaultdict(list)
    for tag, system, socket, gap, scale, flight, beam in START.findall(log):
        if tag not in expectations:
            continue
        appearance, target_ns = expectations[tag]
        check(system == target_ns, f"Actual {system} expected {target_ns} for {tag}")
        check(0. < float(scale) <= 9 and float(gap) < 1., "Transform " + tag)
        if appearance["origin"] == "Weapon" or appearance.get("sockets"):
            check(socket in appearance["sockets"], "Wrong bone or attachment " + tag)
        if appearance["origin"] == "Flight":
            check(flight != "0", "No launch axis " + tag)
        if appearance["origin"] == "Beam":
            check(beam != "0", "Missing beam endpoints " + tag)
        spawns[tag].append({"socket":socket,"gap_cm":float(gap),"scale":float(scale)})
    return spawns


def physical(log, files, look):
    # Only actual, visible samples can carry an axis. The SimCache check runs
    # at the central exposure. This also checks the mesh identity and position.
    snapshots = {}
    for label,mesh,dot,offset in re.findall(r"FX solid=(\w+) prop=(\w+) dot=(-?[.\d]+) offset=([.\d]+)",log):
        if label in files:
            check(label not in snapshots, "Duplicate solid "+label)
            check(mesh == look["flightMesh"]["refPath"].split(".")[-1], "Wrong body "+label)
            check(float(dot)>.999 and float(offset)<.01, "Detached prop "+label)
            snapshots[label] = dict(name=mesh,alignment=float(dot),offset_cm=float(offset))
    check(set(snapshots)==set(files) and len(snapshots)>0, "Missing solid observations "+str(files))
    return snapshots


def projection(tag, origin, visible):
    check(len(visible) >= 2, "No sustained projected effect " + tag)
    travel = max(((x-visible[0][0])**2+(y-visible[0][1])**2)**.5 for x,y in visible)
    if tag == "VillV.Leap":
        check(travel > 55, "Booster attached to the destination gun instead of moving with the pilot")
    if origin == "Flight":
        check(travel > 5, "Stationary projectile " + tag)
    return travel


def audit_transformation(log, captures, contacts, folder):
    samples = re.findall(r"FX pose=(Forge_Mobius_(?:Emergence|Return)_\d+) hand=([\d.-]+) serpent=([\d.-]+)", log)
    poses = {k: (float(hand),float(head)) for k,hand,head in samples}
    check(len(samples)==len(poses)==10, "Missing emergence or recovery phase")
    for phase in ("Emergence","Return"):
        name = "Forge_Mobius_"+phase
        series = captures[name]["samples"]
        check(len(contacts[name])==len(series)==5, "Transformation frame count " + name)
        for number, receipt in enumerate(contacts[name], 1):
            file = f"{name}_{number:02d}"
            sample = series[f"{number:02d}"]
            check(file in poses and sample["active"] and sample["file"] == receipt["file"] == file+".png",
                  "Transformation pose unavailable " + file)
            check(sha256((folder/sample["file"]).read_bytes()).hexdigest()==receipt["sha256"]==sample["sha256"],
                  "Transformation frame changed " + file)
    check(poses["Forge_Mobius_Emergence_05"][1]>0., "Snake head never surfaced")
    hand, head = poses["Forge_Mobius_Return_05"]
    check(hand>0. and head<=0., "Replacement still active or attack below board")
    surfaces = re.findall(r"FX surface=(Forge_Mobius_(?:Emergence|Return)_\d+) count=(\d+) phase=([\d.-]+)", log)
    live = {file for file, (_, z) in poses.items() if z != -9999.}
    check(len(surfaces) == len(live) and {s[0] for s in surfaces} == live, "Missing serpent mesh readings")
    phases = [float(phase) for _,count,phase in sorted(surfaces) if int(count)==3]
    check(len(phases) == len(live) and phases == sorted(phases) and phases[0] == 0 and
          any(.005 < phase < .995 for phase in phases), "No smooth retraction on the three serpent materials")
    return poses


def join(folder, expectations):
    scene = folder.name
    log = (folder/"automation.log").read_text("utf-8", errors="replace")
    check("Result={Success} Name={Review} Path={ElyGambit.Integration.FullFlow.Review}" in log, scene+" failed")
    check(not re.search("texture streaming pool over budget|fatal error|ensure condition failed", log, re.I),
          "Runtime diagnostics " + scene)
    captures = read(folder/"Details/exposures.json")
    contacts = read(folder/"Sheets/frames.json")["samples"]
    check(f"REVIEW=checked set={scene} captures={5*len(captures)} groups={len(captures)}" in log, "Count " + scene)
    check(set(captures) == set(contacts), "Incomplete native sheets " + scene)
    spawns = trace(log, expectations)
    if scene == "Shared":
        check(len(spawns["Combat.Hit.Crit"]) == 1, "Heavy receipt must select its own hit effect exactly once")
        check(len(spawns["Combat.Hit.Shield"]) == len(spawns["Combat.Hit.ShieldBreak"]) == 1,
              "Shield hit and fracture precedence")
        check(len(spawns["Monster.Flower.Seed"]) == len(spawns["Monster.Flower.Bloom"]) == 1, "Warning field lifecycle")
    if scene == "Ocean":
        check(len(spawns["GriseoAdult.Comet"]) == len(spawns["GriseoAdult.Impact"]) == 1 and
              spawns["GriseoAdult.Impact"][0]["scale"] > .95, "Sword wake incorrectly triggers the blast")
    if scene == "Forge":
        check([len(spawns["Pardo."+k]) for k in ["Basic","Glint","Coin","Landing"]] == [5,7,1,2],
              "Pardo stroke, accent, payout or landing count")
        check([event["socket"] for event in spawns["Pardo.Blade"]] == ["Bone_P1_S_01","Bone_P1_S_02"]*2,
              "Both throws need the two moving blade bones")
        check([event["socket"] for event in spawns["Pardo.Throw"]] == ["Bone_P1_S_01"], "Coin launch and blade diverged")
        audit_transformation(log, captures, contacts, folder)
    if scene == "Canvas":
        check([event["socket"] for event in spawns["Knight.Basic"]] == ["Bip002-R-Hand"],
              "Knight blade track must begin at the right gauntlet")
        guns = ["RightGunPoint","LeftGunPoint","RightGunPoint"]
        for tag in ("Eden.Basic","Eden.Projectile"):
            check([s["socket"] for s in spawns[tag]] == guns, "Alternating fire on " + tag)
        check("FX confirmed bubble deactivation on shield break" in log, "Unverified bubble shutdown")
    if scene in {"Abyss","Enrage","Mirror"}:
        echo = {"Abyss":"Mobius","Enrage":"Aponia","Mirror":"Griseo"}[scene]
        count = 3 if scene=="Enrage" else 1
        check(f"FX echo=DA_Hero_{echo} count={count} cleared=1" in log, "Mimic targets and cleanup "+scene)
        required = {"Basic","Ultimate","Pulse","Impact","Seed","Mimic","Spread","Phase2","Barrier"}
        required |= {"Rage"} if scene=="Enrage" else {"Break","Weakness"}
        check({"Corruption."+k for k in required} <= set(spawns), "Incomplete boss action set "+scene)
    if scene == "Prism":
        sockets = {entry["socket"] for key in ("VillV.Basic", "VillV.MainMuzzle") for entry in spawns[key]}
        check(sockets == {"FirePoint1", "FirePoint2", "FirePoint3", "CannonFire"}, "Muzzle coverage")
        count = re.search(r"FX paired=(\d+)", log)
        check(count and int(count[1]) == len(spawns["VillV.Burst"])+len(spawns["VillV.Cannon"]),
              "Unpaired launch")
    rows = {}
    for key, group in captures.items():
        tag = key.removeprefix(scene+"_").replace("_",".")
        if tag not in expectations:
            continue
        check(tag in spawns, "No matching live spawn " + tag)
        frames = group["samples"]
        check(sorted(frames)==["01","02","03","04","05"] and len(contacts[key])==5, "Exposure count " + tag)
        samples = [frames[i] for i in sorted(frames)]
        check(len({entry["sha256"] for entry in samples}) == 5, "Duplicate frame " + tag)
        last = 0.
        visible = []
        for shot, whole in zip(samples, contacts[key]):
            check(shot["age"] > last, "Nonmonotonic trace " + tag)
            last = shot["age"]
            path = folder/shot["file"]
            check(path.name == whole["file"] and sha256(path.read_bytes()).hexdigest()==shot["sha256"]==whole["sha256"],
                  "Capture changed " + str(path))
            if shot["active"] and 0 <= shot["x"] < 1920 and 0 <= shot["y"] < 1080:
                visible.append((shot["x"],shot["y"]))
        travel = projection(tag, expectations[tag][0]["origin"], visible)
        rows[tag] = dict(scene=scene, ns=expectations[tag][1], starts=len(spawns[tag]),
                         sockets=[entry["socket"] for entry in spawns[tag] if entry["socket"] != "None"],
                         max_gap_cm=max((entry["gap_cm"] for entry in spawns[tag] if entry["socket"] != "None"),default=None),
                         active_samples=len(visible), travel_px=round(travel,2),
                         peak_white_pct=max(f["white_pct"] for f in samples), strip=f"{scene}/Details/{key}.jpg")
        if expectations[tag][0]["origin"] == "Flight":
            rows[tag]["solid"] = physical(log,[key+"_"+n for n in sorted(frames)],expectations[tag][0])
    for hero in {"Prism": ("Aponia",), "Canvas": ("Griseo", "Eden")}.get(scene, ()):
        key = hero+".Projectile"
        rows[key]["stroke"] = strokes.review(log, captures, contacts, folder, hero, expectations[key][0], physical)
    check(set(rows)==set(spawns), "Unrecorded actor " + str(set(spawns)-set(rows)))
    return rows


def collect(folder, scenes):
    systems = read(HERE/"Systems.json")
    cues = read(HERE.parent/"Cues.json")
    status = verify_assets(folder/"Data", systems, cues)
    expected = {}
    for key in systems:
        tag, slot = mapping(key)
        if slot == "contactSystem":
            # Contact systems are received from OnStrokeImpact, not GameplayCue spawns.
            continue
        if tag != "GameplayCue.Combat.Death" and tag.startswith((
                "GameplayCue.Hero.", "GameplayCue.Boss.", "GameplayCue.Monster.", "GameplayCue.Board.", "GameplayCue.Combat.")):
            app = cues[tag]["appearance"]
            expected[key] = (app,app[slot]["refPath"].split(".")[-1])
    death = cues["GameplayCue.Combat.Death"]["appearance"]
    for name, slot in [("Allies.Death","alliedSystem"), ("Enemy.Death","system")]:
        expected[name] = (death,death[slot]["refPath"].split(".")[-1])
    check(expected["Enemy.Death"][1] == "NS_CorruptionDissolve", "Enemy death changed")
    rows = defaultdict(list)
    for scene in scenes:
        for key, row in join(folder/scene, expected).items():
            rows[key].append(row)
    check(set(rows)==set(expected), "Missing live cues " + str(sorted(set(expected)-set(rows))))
    cue_frames = 5*sum(map(len,rows.values()))
    status.update(effects=len(rows),cue_frames=cue_frames,
                  frames=sum(sum(len(v["samples"]) for v in read(folder/k/"Details/exposures.json").values())
                             for k in scenes), scenes=scenes)
    (folder/"coverage.json").write_text(json.dumps(dict(status=status,traces=rows),indent=2)+"\n","utf8")
    print(status)


if __name__ == "__main__":
    parser = ArgumentParser()
    parser.add_argument("folder",type=Path)
    parser.add_argument("--scenes",nargs="+",default=["Ocean","Prism","Forge","Canvas","Abyss","Enrage","Mirror","Shared"])
    parser.add_argument("--assets",action="store_true",help="Only validate the cold editor pass")
    args=parser.parse_args()
    if args.assets:
        print(verify_assets(args.folder/"Data", read(HERE/"Systems.json"), read(HERE.parent/"Cues.json")))
    else:
        collect(args.folder,args.scenes)

