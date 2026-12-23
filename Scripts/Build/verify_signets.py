"""Reconcile the signet catalog, compiled asset proofs and graphical PIE sequences."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re

from review_frames import build
from verify_showdown import readbacks, require

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / "Scripts/Build/Presentation"
PREFIX = "GameplayCue.Reward.Signet."
HELD = {"DuskStreet": ("Shield", "State.Shield.Reward"), "Helix": ("Cartridge", "State.Reward.Charge"),
        "Infinity": ("Growth", "State.Reward.InfinityStack"), "Setsuna": ("Haste", "State.Reward.Evasion"),
        "Decimation": ("Frenzy", None), "Discipline": ("Brand", None)}
ANSWERS = {"DuskStreet": "Shell", "Helix": "Salvo", "Decimation": "Siphon"}
PROCS = set(HELD) | {"Wisdom"}
EXTRA = {"LastBanquet", "Unity", "Kindred", "OriginFlower"}
BUTTONS = {"Reverie", "Story"}


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def signet_assets(systems, data, cues, groups):
    """Follow each granted set, the actual Trigger and the authored Niagara materials on disk."""
    files = set()

    def add(package):
        require(package.startswith("/Game/") and not any(p in {"", "..", "."} for p in package[1:].split("/")),
                ("Bad signet reference", package))
        path = ROOT / "Content" / (package[6:] + ".uasset")
        require(path.is_file() and path.stat().st_size > 0, path)
        files.add(path)
        return package

    def link(ref):
        path, name = ref["refPath"].split(".")
        expected = path.rsplit("/", 1)[-1]
        require(name in {expected, expected + "_C"}, ref)
        return add(path)

    folder = "/Game/Assets/FXs/Shared/Signets/"
    for system in systems.values():
        asset = add(system["package"]).rsplit("/", 1)[-1]
        for layer in system["layers"]:
            add(folder + "MI_" + asset.removeprefix("NS_") + "_" + layer["name"])
            add(folder + "M_EG_" + layer["material"])
    actual = set((ROOT / "Content" / folder[6:]).rglob("*.uasset"))
    require(files == actual, ("Unexpected effect asset in Signets", sorted(files ^ actual)))
    data_dir = "/Game/Blueprints/Data/"
    for entry, info in data.items():
        if not entry.startswith("Stigmata/"):
            continue
        choice = info["fields"]
        name = entry.rsplit("_", 1)[-1]
        add(data_dir + entry)
        link(choice["Artwork"])
        link(choice["Icon"])
        key = link(choice["GrantedAbilitySet"]).removeprefix(data_dir)
        require(key.startswith("AbilitySets/") and key in data, (name, key))
        ability = data[key]["fields"]
        tag = ability["Cues"]["Trigger"]["tagName"]
        require(ability["SourceTag"] == choice["StigmataTag"] and tag == PREFIX + name, (name, key, tag))
        add("/Game/Blueprints/FX/GameplayCues/" + cues[tag]["asset"])
    config = load(BASE.parent / "Campaign/DA_GameConfig_Default.json")
    for key in ("SignetCard", "SignetShortcut", "StigmataChoiceModal", "EndgameRouteModal"):
        link(config["Screens"][key])
    sounds = set()
    for key in ("StigmaHover", "StigmaDetails", "StigmaHold", "StigmaConfirm", "StigmaLift", "StigmaLand", "StigmaTransition"):
        variants = {link(ref) for ref in config["Audio"][key]["Variations"]}
        require(variants and not variants.intersection(sounds), ("Missing or shared signet clip", key))
        sounds.update(variants)
    for group in groups:
        for member in group["members"]:
            link(member["art"])
            link(member["crest"])
    return sorted(files)


def catalog():
    data = load(BASE.parent / "Campaign/Catalog.json")
    cues = load(BASE / "Cues.json")
    signs = {tag[len(PREFIX):]: item["appearance"] for tag, item in cues.items()
             if tag.startswith(PREFIX)}
    choices = [path.rsplit("_", 1)[-1] for path in data if path.startswith("Stigmata/")]
    require(len(choices) == len(signs) == 20 and signs.keys() == set(choices), ("Catalog to GCN", choices))
    systems = load(BASE / "CombatFX/Signets.json")
    expected = {"Signet." + name for name in choices} | {"Engraving." + k for k in {*ANSWERS.values(), "Gild"}}
    require(systems.keys() == expected, ("System manifest", systems.keys() ^ expected))
    parents = set()
    budgets = {"Engraving.Gild": .85}
    seals, colors = set(), set()

    def link(key):
        path = systems[key]["package"]
        return path + "." + path.split("/")[-1]

    for name, sign in signs.items():
        key = "Signet." + name
        role, state = HELD.get(name, ("Spark", None))
        require(sign["signetMotion"] == role and sign.get("whileActive", {}).get("tagName") == state, name)
        require(sign["system"]["refPath"] == link(key) and sign["impression"]["refPath"] == link("Engraving.Gild"), name)
        require(sign["bFollow"] or name not in HELD, name)
        require(("discharge" in sign) == (name in ANSWERS), name)
        if name in ANSWERS:
            other = "Engraving." + ANSWERS[name]
            require(sign["discharge"]["refPath"] == link(other), name)
            budgets[other] = sign["lifetime"]
        budgets[key] = sign["lifetime"]
        color = sign["enamel"]
        colors.add(tuple(color[c] for c in "rgb"))
        seals.add(color["a"])
    require(seals == {n / 20 for n in range(1, 21)} and len(colors) == 20, "Non-unique stamp/cut")
    layers = 0
    for key, system in systems.items():
        name = key.split(".")[1]
        rows = system["layers"]
        require(system["package"] == "/Game/Assets/FXs/Shared/Signets/NS_" + key.replace(".", "_"), key)
        require(len({r["name"] for r in rows}) == len(rows) >= 2, key)
        require(any(r["loop"] for r in rows) == (name in HELD), ("Hold lifetime", name))
        require(0 < budgets[key] <= 1.2, key)
        for row in rows:
            layers += 1
            parents.add(row["material"])
            end = row["delay"] + row["life"]
            require(row["delay"] >= 0 and row["life"] > 0 and row["count"] > 0, key)
            # Persistent layers recycle independently. Their orbital phase comes from
            # User.Signet.b so chips need not rebirth on the membrane's boundary.
            require((3.5 <= row["life"] <= 5 and row["delay"] == 0) if row["loop"]
                    else end <= budgets[key], (key, end, budgets[key]))
    require(parents == {"Engrave", "Inclusion", "Jewel", "Silk"} and layers >= 68, (parents, layers))
    groups = load(BASE / "Board/SignetGroups.json")
    require({row["choice"]: len(row["members"]) for row in groups} ==
            dict(DuskStreet=3, Kindred=2, LastBanquet=3, Unity=3, OriginFlower=1, Helix=1, Setsuna=1), "Portrait counts")
    selected = {g["choice"]: g["members"] for g in groups}
    for name in ("Setsuna", "OriginFlower", "Helix"):
        artwork = data["Stigmata/" + ("DA_Route_" if name == "OriginFlower" else "DA_Stigmata_") + name]["fields"]["Artwork"]
        require(artwork == selected[name][0]["art"], ("Single illustration is out of sync", name))
    require(selected["Setsuna"][0]["art"] == selected["DuskStreet"][2]["art"], "Missing full ear tips")
    for row in groups:
        for face in row["members"]:
            uv = face["crop"]
            require(0 <= uv["r"] < uv["g"] <= 1 and 0 <= uv["b"] < uv["a"] <= 1, face)
    packages = signet_assets(systems, data, cues, groups)
    print(f"Signets {len(signs)} cues and cuts, {len(systems)} systems, {layers} layers, {len(parents)} parents,"
          f" {len(packages)} required packages.")
    return signs


def report(folder, scenario, receipt):
    data = load(folder / "Automation/index.json")
    require(len(data["tests"]) == 1 and not (data["failed"] or data["inProcess"] or data["notRun"])
            and data["succeeded"] + data.get("succeededWithWarnings", 0) == 1, "PIE report")
    test = data["tests"][0]
    require(test["fullTestPath"] == "ElyGambit.Integration.FullFlow." + scenario and
            test["state"] == "Success" and not test["errors"], "Wrong PIE test or result")
    warnings = [obj["event"]["message"] for obj in test["entries"] if obj["event"]["type"] == "Warning"]
    require(len(warnings) == test["warnings"] and all(msg.startswith((
        "LogAudioMixerWasapi: Sample rate mismatch. Engine sample rate:",
        "LogAudioMixerWasapi: Device level sample rate conversion will be used.")) for msg in warnings), warnings)
    require(sum(row["event"]["message"] == receipt for row in test["entries"]) == 1, receipt)

def etchings(signs, text, samples, levels):
    detail = {}
    claims = re.findall(r"LogTemp: Display: EG claim id=(\w+) revision=(\d+) held=([\d.]+) stage=(\d+)", text)
    prints = re.findall(r"LogTemp: Display: EG impression id=(\w+) n=(\d+) cue=(\S+) stamp=([\d.]+) audio=(\d+) confirm=(\d+)", text)
    require(len(claims) == len(prints) == 20 and {row[0] for row in claims} == signs.keys(), "Missing claim")
    previous = 0
    order = []
    for n, ((name, revision, held, stage), line) in enumerate(zip(claims, prints), 1):
        actual, number, tag, cut, drops, accepts = line
        require(actual == name and tag == PREFIX + name and n == int(number) == int(drops) == int(accepts)
                and float(cut) == signs[name]["enamel"]["a"], ("Imprint or audio mismatch", name, line))
        require(int(revision) > previous and int(stage) == (7 if name in {"Unity", "OriginFlower", "Story"} else 3),
                ("Stage or stale revision", name, revision, stage))
        previous = int(revision)
        held = float(held)
        require(held == 0 if name in BUTTONS else 1.06 <= held <= 1.32, ("Hold and flash", name, held))
        if name in EXTRA:
            order.extend(("Idle_" + name, "Hover_" + name))
        order.append("Selected_" + name)
        if name not in BUTTONS:
            key = "Hold_" + name
            order.append(key)
            times, sweep = samples[key], levels[key]
            require(.08 < times[0] < .22 and .72 <= times[-1] < .85
                    and all(-.055 <= (t / .85 - p) <= .12 for t, p in zip(times, sweep))
                    and all(a + .006 < b <= 1 for a, b in zip(sweep, sweep[1:])), ("Hold ring", key, times, sweep))
        if name in EXTRA:
            key = "Flash_" + name
            order.append(key)
            require(.85 <= samples[key][0] < samples[key][-1] <= held and levels[key] == [1.] * 5,
                    ("Incomplete flash", key, samples[key], levels[key]))
        key = "Imprint_" + name
        order.append(key)
        require(samples[key][0] < .16 and .75 <= samples[key][-1] <= .85, ("Imprint timings", key, samples[key]))
        detail[name] = dict(revision=previous, held=held, stage=int(stage), ordinal=n, trigger=tag, stamp=float(cut))
    require(list(samples) == order and len(samples) == 70, "Missing or duplicate gesture groups")
    return detail


# Independent acceptance windows for the 5 beats in each controlled effect.
# A long GPU stall can produce 5 different PNGs while skipping the entire mid-section.
PROC_MS = dict(
    DuskStreet=(42, 170, 320, 520, 860), Setsuna=(42, 104, 184, 285, 570),
    Ripple=(55, 140, 230, 315, 460), Decimation=(60, 170, 320, 490, 690),
    Leech=(46, 122, 198, 324, 484), Discipline=(60, 170, 310, 480, 620),
    Switch=(60, 190, 300, 510, 630), Wisdom=(57, 176, 339, 510, 710),
    Infinity=(56, 260, 490, 830, 1150), Stack=(100, 296, 571, 716, 942),
    Salvo=(49, 121, 200, 280, 380), Reward=(65, 149, 274, 397, 522),
    **{f"Helix{n}": (69, 255, 430, 670, 910) for n in (1, 2, 3)})


def echo_timing(samples):
    offsets = {}
    for key, values in samples.items():
        mode, name = key.split("_", 1)
        if mode == "Trigger":
            lifetime = {"Daybreak": 317, "Reverie": 558}.get(name, 625)
            expected = [lifetime * fraction for fraction in (.09, .239, .445, .615, .876)]
        else:
            require(mode == "Proc" and name in PROC_MS, ("Unexpected echo", key))
            expected = PROC_MS[name]
        require(len(values) == len(expected) == 5, ("Missing echo frames", key))
        delta = [1000 * time - target for time, target in zip(values, expected)]
        # Log precision is 10 microseconds. Allow up to two 30 Hz updates after the target.
        require(min(delta) >= -.01 and max(delta) <= 1000/15, ("Missed echo beat", key, delta))
        offsets[key] = [round(d, 3) for d in delta]
    return offsets


def echoes(signs, text, samples, levels):
    events = re.findall(r"LogTemp: Display: EG echo birth=(\w+) tag=(\S+) attached=(\d)", text)
    counts = Counter()
    owners = {"NS_Engraving_" + label: name for name, label in ANSWERS.items()}
    for system, tag, attached in events:
        name = owners.get(system, system.removeprefix("NS_Signet_"))
        require(name in signs and tag == PREFIX + name, ("Cue mismatch", system, tag))
        require(bool(int(attached)) == (system not in owners and signs[name]["bFollow"]), ("Attachment", system))
        counts[system] += 1
    require(set(counts) == (owners.keys() | {"NS_Signet_" + name for name in signs}), ("Active set", counts))
    require(counts["NS_Signet_Helix"] == 1 and counts["NS_Engraving_Salvo"] == 3 and
            counts["NS_Signet_Setsuna"] == counts["NS_Signet_Wisdom"] == 1, ("Charge, evasion or lotus", counts))
    phases = "DuskStreet Setsuna Ripple Decimation Leech Discipline Switch Wisdom Infinity Stack Helix3 Salvo Helix2 Helix1 Reward"
    expect = {"Proc_" + label for label in phases.split()} | {"Trigger_" + name for name in signs.keys() - PROCS}
    require(samples.keys() == expect, ("Combat coverage", samples.keys() ^ expect))
    for name, value in dict(Ripple=.67, Decimation=.66, Leech=1/3, Discipline=1., Switch=1/3,
                            Infinity=.125, Stack=.25, Helix3=1., Helix2=2/3, Helix1=1/3).items():
        key = "Proc_" + name
        require(all(abs(p - value) < (.045 if name in {"Decimation", "Ripple"} else .005) for p in levels[key]),
                (name, value, levels[key]))
    return dict(granted=sorted(PROCS), cue_previews=sorted(signs.keys() - PROCS), births=counts,
                lateness_ms=echo_timing(samples))


def check_particle_colors(text, selecting, signs):
    systems = load(BASE / "CombatFX/Signets.json")
    gild = "Engraving.Gild"
    groups = {}
    for key, system in systems.items():
        if (key == gild) != selecting:
            continue
        name = "NS_" + key.replace(".", "_")
        for label in (list(signs) if selecting else [name]):
            for layer in system["layers"]:
                groups[label, layer["name"]] = layer["count"]
    log = re.findall(r"LogTemp: Display: EG pigment id=(\w+) layer=(\w+) count=(\d+) "
                     r"actual=\((.*?)\) expected=\((.*?)\) all=(\d)", text)
    result = {}
    for key, layer, count, actual, expected, uniform in log:
        require(groups.pop((key, layer), None) == int(count) and uniform == "1",
                ("Unexpected layer, particle count or stale values", key, layer, count, uniform))
        a, b = [list(map(float, values.split(","))) for values in (actual, expected)]
        require(len(a) == len(b) == 4 and all(abs(x - y) < .00075 for x, y in zip(a, b)),
                ("Particle color did not follow the override", key, layer, a, b))
        if selecting:
            require(all(abs(x - signs[key]["enamel"][c]) < .00075 for x, c in zip(a, "rgba")),
                    ("Claim pigment differs from its reward", key, layer))
        result.setdefault(key, {})[layer] = dict(particles=int(count), color=a, user=b)
    require(not groups, ("Missing simulated emitters", list(groups)))
    return result


def verify(folder, scenario, signs):
    text = (folder / "automation.log").read_text("utf8", errors="replace")
    require(not re.search(r"(Fatal error:|Ensure condition failed:|LogBlueprint: Error:|TEXTURE STREAMING POOL OVER BUDGET)", text, re.I),
            "Runtime, budget or blueprint error")
    selecting = scenario == "Etchings"
    report(folder, scenario, "ETCHINGS=checked count=20 held=18 buttons=2 released=18 captures=350" if selecting
           else "ECHOES=checked passives=7 previews=13 charges=3 captures=140 retired=23")
    samples, levels = {}, {}
    shots = re.findall(r"LogTemp: Display: EG inscription shot=(\w+)_(\d\d) t=([\d.]+) stage=\d+ progress=([\d.]+)", text)
    for name, index, age, level in shots:
        seq = samples.setdefault(name, [])
        require(int(index) == len(seq) + 1 and (not seq or seq[-1] < float(age)), ("Sample order", name, seq))
        seq.append(float(age))
        levels.setdefault(name, []).append(float(level))
    require(shots and all(len(v) == 5 for v in samples.values()), "A series lost a sample")
    pigments = check_particle_colors(text, selecting, signs)
    copies = readbacks(text, samples)
    details = (etchings if selecting else echoes)(signs, text, samples, levels)
    build(folder, [0, 0, 1920, 1080], 680, "Sheets")
    sheets = load(folder / "Sheets/frames.json")["samples"]
    require(samples.keys() == sheets.keys() and len(set(x["sha256"] for row in sheets.values() for x in row)) == len(shots),
            "Missing or repeated photograph")
    result = dict(scenario=scenario, checks=details, samples=samples, progress=levels, present=copies, particles=pigments)
    (folder / "signets.json").write_text(json.dumps(result, indent=2) + "\n", "utf8")
    print(f"{scenario} verified {len(samples)} groups, {len(shots)} live Slate frames")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path, nargs="?")
    parser.add_argument("--scenario", choices=("Etchings", "Echoes"))
    args = parser.parse_args()
    if bool(args.folder) != bool(args.scenario):
        parser.error("Folder and scenario must be supplied together.")
    registry = catalog()
    if args.folder:
        verify(args.folder, args.scenario, registry)
