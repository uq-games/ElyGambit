"""Verify the UE showdown log against the live test's PNG times and the authored real-time beats."""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import re
from review_frames import build


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def card_source(root):
    # UE serializes its source metadata as an asset registry tag. Compare the exact imported file,
    # independently of the texture package's compression and LOD settings.
    image = root / "SourceArt/Cards/Enemies20261110/Revision3/Corruption_FirstMeetingCG.png"
    texture = root / "Content/Assets/Cards/Enemies/T_Card_Corruption_Phase2.uasset"
    return checked_source(root, image, texture,
                          "d714c2b085df0f00833dd95abebfbc4e21912528365dbf548a85f87b23b19c93", "CG_07 at 16 s")


def shop_sources(root):
    return {
        "figure": checked_source(root,
            root / "SourceArt/Cards/Enemies20261110/Shop/T_Card_Corruption_Chibi.png",
            root / "Content/Assets/Cards/Enemies/T_Card_Corruption_Chibi.uasset",
            "8aa26182ca83dec221faff3013b71109224570a3e2c466840b5badc8b7b23a4b", "Corruption SD"),
        "back": checked_source(root,
            root / "SourceArt/UI/WanxiangAcrylic_20261019/T_UI_CardBack_FireMoth_v3.png",
            root / "Content/Assets/UI/Textures/BoardTheme/Cards/T_UI_CardBack_FireMoth_v3.uasset",
            "d449ee1df57975284b7685acc9c443080a37bb0ad99788d636dd845c17619550", "Fire Moth")
    }


def checked_source(root, image, texture, expected, label):
    frame = image.read_bytes()
    checksum = hashlib.sha256(frame).hexdigest()
    require(checksum == expected, label + " source changed")
    data = texture.read_bytes()
    tag = data.find(image.relative_to(root).as_posix().encode())
    imported = hashlib.md5(frame, usedforsecurity=False).hexdigest()
    require(tag >= 0 and b'"FileMD5" : "' + imported.encode() + b'"' in data[tag:tag+220],
            label + " does not import the designated source")
    return dict(frame=image.relative_to(root).as_posix(), sha256=checksum, import_md5=imported,
                texture=texture.relative_to(root).as_posix(), asset_sha256=hashlib.sha256(data).hexdigest())


def read_rounds(text):
    rounds, current = [], None
    columns = ("stage", "win", "lethal", "hold", "release", "rate", "start")
    for line in text.splitlines():
        if "LogTemp: Display: EG showdown " not in line:
            continue
        msg = line.split("EG showdown ", 1)[1]
        params = dict(re.findall(r"(\w+)=([^\s]+)", msg))
        if msg.startswith("system=NS_KillSkywardV3 "):
            require(current is None or "stop" in current, "Nested lethal marks")
            current = {"kill": True}
        elif msg.startswith("begin "):
            if current is None or "stop" in current:
                current = {"kill": False}
            require(not current.get("stage"), "Nested start")
            current.update({k: float(params[k]) for k in columns}, effects=[])
            rounds.append(current)
        elif "system" in params:
            require(current and current.get("stage") and "stop" not in current, "Stray VFX")
            current["effects"].append(params["system"])
        elif "t" in params:
            label = msg.split()[0]
            require(current and "stop" not in current and label not in current, "Duplicate cue " + msg)
            current[label] = float(params["t"])
            if label == "launch":
                current.update(socket=params["hand"], distance=float(params["distance"]))
            if label == "apex":
                current.update(mesh=params["mesh"], scale=float(params["scale"]), normal=float(params["normal"]))
            if label == "impact":
                current["count"] = int(params["count"])
    require(current and "stop" in current, "Unclosed scene or stray defeat")
    return rounds


def checked_rounds(text, scenario):
    require(not re.search(r"(Fatal error:|Ensure condition failed:|LogBlueprint: Error:)", text, re.I),
            "Runtime or blueprint error")
    passes = read_rounds(text)
    photos = scenario == "Showdown"
    stages = [1, 2, 3, 4, 5] if photos else list(range(1, 8)) + ([7] if scenario == "Retry" else [])
    require([r["stage"] for r in passes] == stages, ("Wrong stage sequence", passes))
    for i, r in enumerate(passes):
        keys = {"challenge", "launch", "apex", "impact", "response", "count", "stop"}
        require(keys.issubset(r), ("Missing event", keys.difference(r)))
        require(r["win"] in (0, 1) and r["lethal"] in (0, 1), ("Not a result", r))
        require(abs(r["start"] + r["release"] / r["rate"] - 1.15) < .005 if r["rate"] > 0 else False,
                ("Unaligned montage", r))
        require(r["hold"] == .9 and r["release"] > 0 and 0 < r["rate"] <= 2.25, ("Bad hold/pose", r))
        require(bool(r["lethal"]) == r["kill"], ("Implied final hit", r))
        require(r["count"] == i+1 and r["socket"] != "None" and r["distance"] > 0, ("Emit/land", r))
        if photos:
            require(bool(r["win"]) == (i == 4) and r["lethal"], ("Controlled result", r))
        family = "Crystal" if r["win"] else "Corruption"
        expected = [f"NS_{family}{name}_R2" for name in ("Flash", "Projectile", "Hit")]
        motif = "Rose" if r["win"] else "Thorn"
        expected = [f"NS_Showdown_{motif}Draw", *expected[:2], f"NS_Showdown_{motif}Wake",
                    expected[2], f"NS_Showdown_{motif}Hit"]
        piece, size = ("RoseLyre", 1.08) if r["win"] else ("VoidMandible", .92)
        require(r["mesh"] == "SM_Flight_" + piece and r["scale"] == size and .6 <= r["normal"] <= 1.,
                ("Wrong or unreadable model", r))
        require(r["effects"] == expected, ("Wrong shot sequence", r))
        skipped = photos and i in {1, 2, 3}
        for key, at in (("challenge", 0), ("launch", 1.15), ("apex", 1.55), ("impact", 1.95), ("response", 2.20)):
            require(at <= r[key] < at + .060, (key, r))
        require(("skip" if skipped else "recover") in r, ("Missing tail", r))
        if skipped:
            require(2.4 <= r["skip"] < 3.25 and r["stop"] == r["skip"] and "recover" not in r, ("Bad skip", r))
        else:
            require(3.25 <= r["recover"] < 3.31 and 4.24 <= r["stop"] <= 4.30 and "skip" not in r, ("Bad end", r))
    return passes


def readbacks(text, samples):
    copies = re.findall(r"LogTemp: Display: EG Slate readback frame=(\d+) extent=(\d+x\d+) format=(\d+) file=(\w+)\.png", text)
    expected = [f"{name}_{i:02}" for name, seq in samples.items() for i in range(1, len(seq) + 1)]
    require([row[3] for row in copies] == expected, "Unexpected PIE window, missing capture or sample order")
    frames = [int(row[0]) for row in copies]
    require(all(a < b for a, b in zip(frames, frames[1:])), "Repeated Slate frame")
    require(all(row[1] in ("1920x1080", "1926x1086") for row in copies), "Wrong Slate dimensions")
    require(len({row[2] for row in copies}) == 1, "Swapchain changed during capture")
    return {name: dict(frame=int(number), extent=size, format=int(fmt)) for number, size, fmt, name in copies}


def verify(folder, scenario):
    text = (folder / "automation.log").read_text("utf8", errors="replace")
    passes = checked_rounds(text, scenario)
    photos = scenario == "Showdown"
    samples = collections.defaultdict(list)
    if photos:
        report = json.loads((folder / "Automation/index.json").read_text("utf-8-sig"))
        # The UE report places a passing run with device resampling in succeededWithWarnings.
        # Check the actual success and reject any warning outside the two known WASAPI messages.
        require(len(report["tests"]) == 1 and not (report["failed"] or report["inProcess"] or report["notRun"])
                and report["succeeded"] + report.get("succeededWithWarnings", 0) == 1, "PIE report")
        test = report["tests"][0]
        require(test["fullTestPath"] == "ElyGambit.Integration.FullFlow.Showdown" and
                test["state"] == "Success" and not test["errors"], "Wrong PIE test or result")
        warnings = [obj["event"]["message"] for obj in test["entries"] if obj["event"]["type"] == "Warning"]
        require(len(warnings) == test["warnings"] and all(msg.startswith((
            "LogAudioMixerWasapi: Sample rate mismatch. Engine sample rate:",
            "LogAudioMixerWasapi: Device level sample rate conversion will be used.")) for msg in warnings),
            warnings)
        for obj in report["tests"][0]["entries"]:
            msg = obj["event"]["message"]
            match = re.search(r"showdown (\w+)_(\d\d) t=([\d.]+)", msg)
            if match:
                name, index, value = match.groups()
                require(int(index) == 1 + len(samples[name]), ("Sample order", name))
                samples[name].append(float(value))
        require(any(re.fullmatch(r"SHOWDOWN=checked captures=105 receipts=5 slot=[0-3] pressure=50-80-65 rolls=7",
                                 row["event"]["message"]) for row in test["entries"]), "Missing interaction receipt")
        required = {"Pressure_" + key for key in ("Open", "Preview", "Low", "High", "Deep")}
        required.update("Shop_" + key for key in ("Safe", "Missed", "Tainted", "Hover", "Clean", "Sold"))
        require(required <= samples.keys(), ("Missing shop samples", required - samples.keys()))
        require(len(samples) == 21 and all(len(t) == 5 and all(a < b for a,b in zip(t,t[1:]))
                                          for t in samples.values()), ("Missing samples", samples))
        for result in ("Victory", "Defeat"):
            for beat, start, end in (("Hold", 0, .9), ("Challenge", .9, 2.05), ("Flight", 2.05, 2.85),
                                     ("Hit", 2.85, 4.15), ("Recover", 4.15, 5.2)):
                key = result + "_" + beat
                require(key in samples and all(start <= t < end for t in samples[key]), (key, samples.get(key)))
        build(folder, [0, 0, 1920, 1080], 680, "Sheets")
        sheets = json.loads((folder / "Sheets/frames.json").read_text("utf8"))["samples"]
        require(samples.keys() == sheets.keys(), "Photo mismatch")
        for key, seq in sheets.items():
            require(len(set(row["sha256"] for row in seq)) == 5, ("Identical captures", key))
    root = Path(__file__).resolve().parents[2]
    result = {"rounds": passes, "samples": samples, "reference": card_source(root), "shop_art": shop_sources(root)}
    if photos:
        result["present"] = readbacks(text, samples)
    (folder / "showdown.json").write_text(json.dumps(result, indent=2) + "\n", "utf8")
    print(f"{scenario} checked {len(passes)} impacts, {sum('skip' in r for r in passes)} skips, "
          f"{sum(map(len, samples.values()))} captures")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--scenario", choices=("Showdown", "Natural", "Retry"), default="Showdown")
    args = parser.parse_args()
    verify(args.folder, args.scenario)

