"""Derive the Shipping IoStore roots from the same manifests that author the five modules."""
from __future__ import annotations

import argparse
from collections import defaultdict
import json
from pathlib import Path
import re

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
CONTENT = ROOT / "Content"
BUILD = ROOT / "Scripts/Build"
CAMPAIGN = BUILD / "Campaign"
VFX = BUILD / "Presentation"
MANIFEST = HERE / "RequiredRuntimeAssets.json"
REF = re.compile(r"^(/(?:Game|Engine)/[A-Za-z0-9_/]+)(?:\.([A-Za-z0-9_]+))?$")


def load(path: Path):
    return json.loads(path.read_text("utf-8-sig"))


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def packages(value):
    if isinstance(value, dict):
        for entry in value.values():
            yield from packages(entry)
    elif isinstance(value, list):
        for entry in value:
            yield from packages(entry)
    elif isinstance(value, str) and value.startswith(("/Game/", "/Engine/")):
        match = REF.fullmatch(value)
        require(match is not None, ("invalid object path", value))
        name, obj = match.groups()
        require(obj in (None, name.rsplit("/", 1)[1], name.rsplit("/", 1)[1] + "_C"), value)
        yield name


def generate():
    roots = defaultdict(set)

    def add(name, reason):
        require(REF.fullmatch(name) and "." not in name and "//" not in name, name)
        roots[name].add(reason)

    def match(folder, glob, reason, minimum):
        files = sorted((CONTENT / folder).glob(glob))
        require(len(files) >= minimum, (folder, glob, "missing content", minimum))
        for asset in files:
            add("/Game/" + asset.relative_to(CONTENT).with_suffix("").as_posix(), reason)

    catalog = load(CAMPAIGN / "Catalog.json")
    cues = load(VFX / "Cues.json")
    require(len(catalog) >= 95 and len(cues) >= 141, "incomplete catalog or cue source")
    data = set(catalog) | {"Config/DA_GameConfig_Default", "Runs/DA_Run_MainCampaign"}
    data.update("Tables/" + file.stem for file in CAMPAIGN.glob("*T_*.json"))
    on_disk = {(f.relative_to(CONTENT / "Blueprints/Data")).with_suffix("").as_posix()
               for f in (CONTENT / "Blueprints/Data").rglob("*.uasset")}
    require(data == on_disk and len(data) >= 102, ("data package drift", sorted(data ^ on_disk)))
    for key in data:
        add("/Game/Blueprints/Data/" + key, "data")
    for cue in cues.values():
        add("/Game/Blueprints/FX/GameplayCues/" + cue["asset"], "GAS tag scan")
    require(len({cue["asset"] for cue in cues.values()}) == len(cues), "reused notify")
    for path in sorted(CAMPAIGN.glob("*.json")) + sorted(VFX.rglob("*.json")):
        for name in set(packages(load(path))):
            add(name, path.stem)
    for ini in ("DefaultGame.ini", "DefaultEngine.ini", "DefaultInput.ini"):
        text = (ROOT / "Config" / ini).read_text("utf-8-sig")
        for name in re.findall(r"(?m)^(?:InputData|GameDefaultMap|DefaultTouchInterface)=(/(?:Game|Engine)/[\w/]+)", text):
            add(name, ini)

    # Mark the full reviewed runtime sets, including instances referenced by Niagara renderers.
    match("Assets/FXs", "**/Combat20261219/**/*.uasset", "combat renderer", 495)
    for part in ("Cloud", "Star", "Mask"):
        add("/Game/Assets/Characters/ElysiaHerrscherOfHuman/Combat20261101/"
            "HumanOriginRebuild20261107/Textures/T_C2_StarSea_" + part, "star sea surface")
    match("Assets/FXs/Shared/Signets", "*.uasset", "engraving renderer", 96)
    match("Assets/FXs/Shared/Showdown", "*.uasset", "settlement renderer", 27)
    match("Assets/FXs", "**/SM_Flight_*.uasset", "flight mesh", 18)
    match("Blueprints/UI", "**/WBP_*.uasset", "screen", 25)
    match("Blueprints/UI/Input", "*.uasset", "input", 4)
    match("Blueprints/UI/Styles", "BP_Text_Floating*.uasset", "floating values", 7)
    match("Assets/UI/Materials", "M_UI_*.uasset", "board material", 6)
    for leaf in ("F_EG_BarlowImpact", "FF_EG_BarlowImpact"):
        add("/Game/Assets/UI/Fonts/" + leaf, "combat numbers")
    for leaf in ("M_UI_StigmaC_ProgressReveal", "M_UI_StigmaPortraitClean", "M_UI_StigmaC_Backlight"):
        add("/Game/Assets/UI/Textures/StigmataSelectionC20261105/" + leaf, "signet selection")
    add("/Game/Blueprints/UI/Styles/BP_Text_UnitLevel", "unit gauge")
    add("/Game/Blueprints/UI/Styles/BP_Text_HandOverflow", "hand limit warning")
    add("/Game/Assets/Environments/Board/Materials/M_ElysianBoardMuted", "board surface")

    # A failed Cook must not change what the audit requires. Resolve against source content only.
    assets = []
    for name, reasons in sorted(roots.items()):
        suffix = ".uasset"
        if name.startswith("/Game/"):
            base = CONTENT / name[6:]
            paths = [base.with_suffix(ext) for ext in (".uasset", ".umap") if base.with_suffix(ext).is_file()]
            require(len(paths) == 1 and paths[0].stat().st_size > 0, ("missing or ambiguous", name, sorted(reasons)))
            suffix = paths[0].suffix
        assets.append(dict(package=name, extension=suffix, reason=" + ".join(sorted(reasons))))
    require(len(assets) == len({row["package"].casefold() for row in assets}), "case collision")
    return dict(version=1,
                scope="UE 5.9 configured roots, active data, notifies, presentation manifests and audited renderer/UI assets. Not a transitive dependency proof.",
                maintenance="Generated by Scripts/Release/runtime_assets.py --write. Regenerate from source only.",
                assets=assets)


def validate(saved, expected):
    require(saved == expected, "RequiredRuntimeAssets.json differs from current runtime sources")
    return len(expected["assets"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true", help="update the checked-in source manifest")
    args = parser.parse_args()
    current = generate()
    if args.write:
        MANIFEST.write_text(json.dumps(current, ensure_ascii=False, indent=2) + "\n", "utf8", newline="\n")
    print("IoStore source roots verified", validate(load(MANIFEST), current))


if __name__ == "__main__":
    main()
