"""Offline reverse map and per-package hashes. Run the MCP Verify scripts in a fresh editor too."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
import json
import math

HERE = Path(__file__).resolve().parent
CONTENT = HERE.parents[3] / "Content"
SHARED = "/Game/Assets/FXs/Shared/Combat20261219"


def read(p):
    return json.loads(p.read_text("utf-8-sig"))


def check(ok, message):
    if not ok:
        raise ValueError(message)


def disk(package):
    check(package.startswith("/Game/Assets/FXs/") and ".." not in package and "." not in package, package)
    return (CONTENT / package[6:]).with_suffix(".uasset")


def mapping(key):
    if key.endswith(".Contact"):
        return "GameplayCue.Hero." + key.removesuffix(".Contact") + ".Projectile", "contactSystem"
    if key == "Combat.Departure":
        return "GameplayCue.Combat.Death", "alliedSystem"
    if key.startswith("Corruption."):
        return "GameplayCue.Boss." + key, "system"
    if key.startswith("Signet."):
        return "GameplayCue.Reward." + key, "system"
    if key.startswith(("Combat.", "Monster.", "Board.")):
        return "GameplayCue." + key, "system"
    return "GameplayCue.Hero." + key, "system"


def distinct_combat(bindings):
    systems, settings = {}, {}
    for tag, spec in bindings.items():
        if tag.startswith("GameplayCue.Reward."):
            continue
        app = spec["appearance"]
        system = app["system"]["refPath"]
        key = tuple(app[k] for k in ("origin","scale","height","lifetime"))
        check(system not in systems, f"Reused effect {tag} and {systems.get(system)}")
        check(key not in settings, f"Template tuning {tag} and {settings.get(key)}")
        systems[system] = tag
        settings[key] = tag
    return set(systems.values())


def distinct_flights(systems):
    # Only include the structural branches taken by the active trail. Changing a
    # colour, width, lifetime, drift, spin rate or emitter name is not a new form.
    contours = {}
    for name, system in systems.items():
        cuts = []
        for layer in system["layers"]:
            if not layer["flight"]:
                continue
            material, style = layer["material"], layer["design"][0]
            pattern = 0
            if material == "Prism" and style == 1:
                pattern = layer["motion"][0]
                check(pattern in range(6), "Unsupported fletching " + name)
            elif material == "Prism" and style == 13:
                weight = layer["motion"][0]
                pattern = 3 if weight > .95 else 2 if weight > .8 else 1 if weight < .2 else 0
            cuts.append((material,style,pattern))
        if cuts:
            signature = tuple(sorted(cuts))
            check(signature not in contours, f"Duplicate projectile contour {name} and {contours.get(signature)}")
            contours[signature] = name
    return contours


def check_model(ref, source):
    name = ref["name"]
    axes = ref["dimensions"]
    check(name.startswith("SM_Flight_") and name[10:].isascii() and name[10:].isalpha() and len(axes) == 3 and
          all(10. < d <= 600. for d in axes) and 40 <= ref["triangles"] <= 1500, "Invalid solid " + name)
    check(ref["flat"] or axes[0] > axes[1]*1.55, "Unclear longitudinal axis " + name)
    if source is not None:
        path = source/(name+".fbx")
        check(path.is_file() and sha256(path.read_bytes()).hexdigest() == ref["sha256"], "Source drift " + name)


def check_stroke(tag, look):
    path = look.get("shotPath", "Ballistic")
    span, hold = look.get("spanLimit", 0), look.get("contactHold", 0)
    if path == "Ballistic":
        check(span == hold == 0 and not look.get("contactSystem"), "Unexpected stroke " + tag)
    else:
        check(path in ("Skyfall", "Paint", "Chord") and look["origin"] == "Flight" and
              0 < span <= 1250 and 0 < hold <= .25 and look.get("contactSystem") and not look.get("whileActive") and
              not look.get("arcLift") and not look.get("bSpinInPlane") and
              (path == "Chord") == bool(look.get("sockets")) and
              (path != "Paint" or not look.get("bankLimitDegrees")), "Invalid stroke " + tag)


def audit_meshes(bindings, strict):
    specs = read(HERE/"Flight.json")
    base = "/Game/Assets/FXs/Shared/Flight/"
    body_files = {disk(base+"M_EG_FlightInlay")}
    desired = {"GameplayCue."+n for n in specs}
    check({k for k,v in bindings.items() if v["appearance"]["origin"]=="Flight"} == desired and
          len(specs) >= 16, "Incomplete physical flight library")
    for tag,entry in bindings.items():
        look = entry["appearance"]
        lift = look.get("arcLift", 0.)
        check(math.isfinite(lift) and lift >= 0. and (not lift or tag in desired), "Invalid arc "+tag)
        if tag not in desired:
            check(not any(look.get(k) for k in ("flightMesh","spinDegreesPerSecond","bSpinInPlane","bankLimitDegrees")),
                  "Unexpected projectile on "+tag)
            continue
        ref = specs[tag.removeprefix("GameplayCue.")]
        name = ref["name"]
        check_model(ref, CONTENT.parent/"SourceArt/Weapons/Derived/Flight" if strict else None)
        file = disk(base+name)
        check(file not in body_files and look.get("flightMesh",{}).get("refPath") == base+name+"."+name,
              "Incorrect flight mesh "+tag)
        bank = look.get("bankLimitDegrees",0.)
        check(0 <= bank <= 45 and not (bank and ref["flat"]), "Invalid bank " + tag)
        check(look.get("spinDegreesPerSecond") == ref["spin"] and 0. < abs(ref["spin"]) < 1440 and
              look.get("bSpinInPlane") is ref["flat"] and not entry["loop"], "Invalid spin "+tag)
        inlay = look.get("inlay",{})
        check(set(inlay)==set("rgba") and all(math.isfinite(c) and c>=0 for c in inlay.values()) and
              any(inlay[k]>.1 for k in "rgb") and
              (inlay["a"]==0 if ref["flat"] else 2 <= inlay["a"] < .5*ref["dimensions"][1]),
              "Invalid inlay "+tag)
        body_files.add(file)
    if strict:
        check(set(disk(base+"M_EG_FlightInlay").parent.glob("*.uasset")) == body_files, "Orphan or missing physical prop")
        check((HERE/"FlightInlay.ush").is_file() and (HERE/"forge_projectiles.py").is_file(), "No prop sources")
    return body_files


def check_readability(battle, signets, profiles):
    """Check the actual spawn budgets. Ribbon segments and one-off silhouettes are not debris."""
    def cover(key):
        return profiles[key]["coverage"]

    for key, settings in profiles.items():
        check(set(settings) == {"coverage", "saturation", "emission"} and
              all(0 < value <= 1 and math.isfinite(value) for value in settings.values()), "Invalid response " + key)
    check(cover("Aura") <= .15 < cover("Strike") < cover("Skill") < cover("Ultimate") <= cover("Boss"),
          "Reversed intensity tiers")
    check(cover("Aura") < cover("Trigger") <= cover("Skill") and cover("Departure") <= cover("Strike"),
          "Misplaced feedback tier")
    totals = {}
    for channel, effects, material in [("battle", battle, "Motes"), ("signets", signets, "Inclusion")]:
        count = 0
        for key, asset in effects.items():
            profile = asset.get("profile")
            check(profile in profiles, "Missing response " + key)
            rows = asset["layers"]
            if key.startswith("Signet."):
                check(profile == ("Aura" if any(item["loop"] for item in rows) else "Trigger"),
                      "Wrong signet emphasis " + key)
            if key.endswith(".Basic"):
                check(profile == "Strike", "Wrong normal attack tier " + key)
            if key.endswith(".Ultimate"):
                check(profile == ("Boss" if key.startswith("Corruption.") else "Ultimate"), "Wrong ultimate tier " + key)
            for row in rows:
                amount = row["count"]
                check(isinstance(amount, int) and amount > 0 and 0 < row.get("emphasis", 1.) <= 1.,
                      "Invalid layer weight or spawn count " + key)
                if row["material"] == material:
                    count += amount
                if row["name"] == "Perimeter":
                    check(row["floor"] and row["design"][0] == 25 and row.get("emphasis", 1.) == 1.,
                          "Lost danger border " + key)
        totals[channel] = count
    return totals


def evaluate(systems, bindings, verify=False, full=False):
    packages, files, materials = set(), set(), set()
    count = 0
    pairs = set()
    for key, model in systems.items():
        tag, prop = mapping(key)
        check(tag in bindings and (tag, prop) not in pairs, key)
        pairs.add((tag, prop))
        info = bindings[tag]
        appearance = info["appearance"]
        path = model["package"]
        asset = path.split("/")[-1]
        check(asset.startswith("NS_") and path not in packages, key + " name conflict")
        check(appearance.get(prop,{}).get("refPath") == path + "." + asset, "Stale " + key)
        packages.add(path)
        files.add(disk(path))
        check_stroke(tag, appearance)
        if prop == "contactSystem":
            check(any(l.get("floor") for l in model["layers"]) and
                  all(l["life"]+l["delay"] <= appearance["contactHold"] and not l["loop"] for l in model["layers"]),
                  "Surface response outlives its stroke " + key)
        origin = "Floor" if prop == "contactSystem" else appearance["origin"]
        layers = model["layers"]
        required = appearance.get("whileActive", {}).get("tagName")
        if required:
            check(required.startswith("State.") and not info["loop"], "Invalid owner of "+key)
        if origin == "Board":
            check(appearance["referenceRadius"] > 0 and not appearance["bFollow"], "Invalid board extent " + key)
        if origin == "Flight":
            check(appearance["height"] == 0, "Flight must start on the actual launch point " + key)
        check(layers and len(set(l["name"] for l in layers)) == len(layers), key + " emitters")
        check(all(math.isfinite(appearance[k]) for k in ("height","lifetime","scale","referenceRadius")), tag)
        check(appearance["scale"] > 0 and appearance["referenceRadius"] >= 0, tag)
        check(any(l["flight"] for l in layers) == (origin == "Flight"), key + " missing flight link")
        check(any(l["material"] == "Conductor" for l in layers) == (origin == "Beam"), key + " beam mismatch")
        if origin in ("Beam", "Flight"):
            check(appearance["bFollow"], key + " detached")
        if origin == "Weapon":
            check(appearance.get("sockets") and all(appearance["sockets"]), key + " socket")
        if info["loop"]:
            check(any(l["loop"] for l in layers), tag + " does not persist")
        for layer in layers:
            count += 1
            materials.add(layer["material"])
            check(layer["count"] > 0 and layer["life"] > 0 and layer["units"] > 0 and layer["delay"] >= 0, key)
            check(all(math.isfinite(layer[name]) for name in ["count","life","units","delay"]), "Invalid timing "+key)
            if layer.get("wall"):
                check(layer["material"]=="Veil" and origin=="Board" and len(layer["wall"])==2 and
                      all(math.isfinite(n) and n>0 for n in layer["wall"]), "Bad divider "+key)
            if layer.get("floor"):
                expected = "StarSea" if key == "Human.StarSea" else "Prism"
                check(layer["material"] == expected and not layer["flight"], "Bad ground plane "+key)
            check(appearance["lifetime"] >= layer["life"] + layer["delay"], "Premature cutoff " + key)
            for field in ["design","motion","ink","light"]:
                check(len(layer[field]) == 4 and all(map(math.isfinite, layer[field])), key + " " + field)
            mi = "MI_" + asset[3:] + "_" + layer["name"]
            files.add(disk(path).with_name(mi+".uasset"))
    if full:
        check_readability(systems, read(HERE/"Signets.json"), read(HERE/"Readability.json"))
        profile = read(HERE.parents[1]/"Campaign"/"Catalog.json")["Heroes/DA_Hero_Mobius"]["fields"]["PresentationProfile"]
        serpent, = [track for motion in profile["motions"] for track in motion.get("tracks", [])
                    if track["part"] == "Mobius_SKL02_Snake"]
        check(serpent["driver"] == "Graph" and serpent["retractParameter"] == "Retract"
              and 0 < serpent["retractSeconds"] < serpent["duration"], "Lost serpent retraction")
        base = "/Game/Assets/FXs/Characters/Mobius/Combat20261219/"
        check((HERE/"Serpent.ush").is_file(), "No skeletal shader source")
        files.add(disk(base+"M_EG_Serpent"))
        assignments = {item["slot"]:item["material"]["refPath"] for item in serpent["materials"]}
        check(len(assignments) == len(serpent["materials"]) == 3, "Incomplete serpent surface")
        for slot, index in enumerate((1, 0, 2)):  # Authored slots are Body_02, Body_01, Weapon
            name = f"MI_EG_Serpent_{index}"
            check(assignments[slot] == base + name + "." + name, f"Atlas mismatch on slot {slot}")
            files.add(disk(base+name))
        human = read(HERE.parents[1]/"Campaign"/"Catalog.json")["Heroes/DA_Hero_Human"]["fields"]["PresentationProfile"]
        limbs = [track for motion in human["motions"] for track in motion.get("tracks", [])
                 if track["part"] == "IceBow"]
        bow = "/Game/Assets/FXs/Characters/Elysia/Combat20261219/"
        check(len(limbs)==2 and all(t["driver"]=="Graph" and t["mesh"]["refPath"].endswith(".SK_C2_IceBow_TwoUV")
              and t["materials"] == [{"slot":0, "material":{"refPath":bow+"M_EG_TidalBow.M_EG_TidalBow"}}]
              for t in limbs), "Lost two-chart glass or bow sequence")
        check({t["sequence"]["refPath"].split(".")[-1] for t in limbs} ==
              {"A_C2_Charge_Bow_First","A_C2_Charge_Bow_Repeat"}, "Missing bow draw cycle")
        check((HERE/"TidalBow.ush").is_file() and (HERE/"bow_field.py").is_file(), "Missing field recipe")
        files.update((disk(bow+"M_EG_TidalBow"), disk(bow+"T_EG_TidalField")))
        files.add(CONTENT/"Blueprints/Data/Heroes/DA_Hero_Human.uasset")
        require = distinct_combat(bindings) - {"GameplayCue.Combat.Death"}
        check(((require - {k for k, prop in pairs if prop == "system"}) == set()), "Missing hero or boss binding, or shared cue")
        check(("GameplayCue.Combat.Death","alliedSystem") in pairs, "Missing ally death")
        check(len(require)>=119 and sum(tag.startswith("GameplayCue.Boss.") for tag in require)>=12,
              "Incomplete combat library")
        for key, tag in (("Griseo.Bubble","State.Hero.Bubble"), ("GriseoAdult.Aura","State.Summon.Upgraded"),
                         ("CollapsedHua.Shield","State.Shield.Phoenix"), ("Corruption.Barrier","State.Boss.Barrier"),
                         ("Corruption.Weakness","State.Boss.Weakness")):
            app=bindings[mapping(key)[0]]["appearance"]
            check(app.get("whileActive",{}).get("tagName")==tag, "Unbound active state "+key)
        check(materials=={"Conductor","Motes","Prism","Veil","StarSea"}, "Unexpected material set")
        domain = [(key, layer) for key, spec in systems.items() for layer in spec["layers"]
                  if layer["material"] == "StarSea"]
        check(len(domain)==1 and domain[0][0]=="Human.StarSea", "Expected a unique star sea floor")
        floor = domain[0][1]
        look = bindings["GameplayCue.Hero.Human.StarSea"]["appearance"]
        scale = look["scale"]
        check(look["origin"] == "Board" and look["referenceRadius"] == 1750,
              "Star sea grid must align with the board, independent of the caster")
        check(floor.get("floor") and not floor["loop"] and floor["life"] == 12 and floor["count"] == 1
              and floor["design"] == [7,500,scale,floor["units"]] and floor["units"]*scale >= 5250,
              "Star sea must cover the disk throughout the transformation and Origin")
        for part in ("Cloud", "Star", "Mask"):
            files.add(CONTENT / "Assets/Characters/ElysiaHerrscherOfHuman/Combat20261101" /
                      "HumanOriginRebuild20261107/Textures" / f"T_C2_StarSea_{part}.uasset")
        files.update(audit_meshes(bindings, verify))
        for key in read(HERE/"Corruption.json"):
            files.add(disk("/Game/Assets/FXs/Shared/BoardPolish20261109/CorruptionManifestation20261210/" + key))
        for hero, path in (("Aponia", "Skyfall"), ("Griseo", "Paint"), ("Eden", "Chord")):
            model = bindings["GameplayCue.Hero."+hero+".Projectile"]["appearance"]
            check(("GameplayCue.Hero."+hero+".Projectile","contactSystem") in pairs, "Missing response " + hero)
            check(model.get("shotPath") == path, "Wrong path for " + hero)
            check(max(layer["life"] + layer["delay"] for layer in systems[hero+".Projectile"]["layers"]
                      if layer["flight"]) >= .3 + model["contactHold"], "Stroke truncated at contact " + hero)
        check(len(distinct_flights(systems)) >= 16, "Incomplete projectile contours")
        files.update(CONTENT/path for path in [
            "Assets/Maps/Gameplay/L_ElysianBoard_7x7.umap",
            "Assets/Environments/Board/Materials/M_ElysianBoardMuted.uasset",
            "Blueprints/UI/Board/WBP_UnitVitals.uasset", "Blueprints/UI/Styles/BP_Text_UnitLevel.uasset"])
    for mat in materials:
        files.add(disk(SHARED + "/M_EG_" + mat))
        check((HERE / (mat + ".ush")).is_file(), "No graph source " + mat)
    result = dict(systems=len(systems), layers=count, materials=sorted(materials), packages=len(files))
    if verify:
        referenced = {disk(model["package"]) for model in systems.values()}
        all_refs = {disk(item["appearance"][prop]["refPath"].split(".")[0])
                    for item in bindings.values() for prop in ("system", "alliedSystem", "contactSystem") if item["appearance"].get(prop)}
        check(referenced <= all_refs, "Unreachable system")
        check(all(p.is_file() for p in all_refs), "Missing cue system: "+str([str(p) for p in all_refs if not p.exists()]))
        found = set((CONTENT/"Assets/FXs").rglob("Combat20261219/*.uasset"))
        check(not found-files, "Orphaned release effects: "+str([str(p) for p in found-files]))
        check(all(f.is_file() for f in files), "Missing system, parent or instance")
        result["sha256"] = {p.relative_to(CONTENT).as_posix():sha256(p.read_bytes()).hexdigest() for p in sorted(files)}
    return result


if __name__ == "__main__":
    parser = ArgumentParser()
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--full",action="store_true")
    args = parser.parse_args()
    result = evaluate(read(HERE/"Systems.json"), read(HERE.parent/"Cues.json"), verify=True, full=args.full)
    args.output.write_text(json.dumps(result,indent=2)+"\n", encoding="utf8")
    print({k:v for k,v in result.items() if k != "sha256"})

