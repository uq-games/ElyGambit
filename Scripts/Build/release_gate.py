"""Collect release evidence. Run after Test-UE59 and the corresponding two MCP verifies.

This is an offline consistency check of saved receipts, not a substitute for loading assets.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re


def load(file):
    return json.loads(file.read_text(encoding="utf-8-sig"))


def check(ok, message):
    if not ok:
        raise ValueError(message)


def verified(file, expected):
    rows = re.findall(r"(?m)^Verified (.+)$", file.read_text(encoding="utf-8-sig"))
    check(len(rows) == len(expected) and set(rows) == expected,
          f"Mismatch for {file}: missing {expected-set(rows)} extra {set(rows)-expected}")
    return len(rows)


def source_contract(root):
    # Include fixtures as well as production classes. The architectural score remains 27 separate checks.
    forbidden = re.compile(r"/Game/|\bF(?:Object|Class)Finder(?:Optional)?\b|WidgetTree\s*->\s*ConstructWidget\s*<")
    debug = re.compile(r"ULineBatchComponent|DrawLines|DrawDebug\w*")
    seen = set()
    files = 0
    for path in sorted((root / "Source").rglob("*")):
        if path.suffix not in {".h", ".cpp", ".inl", ".hpp"}:
            continue
        module = path.relative_to(root / "Source").parts[0]
        seen.add(module)
        source = path.read_text("utf-8-sig")
        check(not forbidden.search(source), f"Asset path, finder or widget construction in {path}")
        if module in ("ElyGambitPresentation", "ElyGambitUI"):
            check(not debug.search(source), f"Debug geometry in {path}")
        files += 1
    check({"ElyGambitPresentation", "ElyGambitUI"} <= seen, "Missing visual modules")
    return dict(files=files, forbidden=0, debug_primitives=0)


def collect(phase, checks, data, cue_file):
    tests = phase / checks
    records = phase / data
    architecture = tests / "architecture.json"
    rules = load(architecture)
    metrics = rules["nonTestTextMatches"]
    check(not rules["errors"] and len(metrics) == 27 and not any(metrics.values()), "Architecture mismatch")
    inputs = [architecture]
    targets = ("ElyGambitEditor", "ElyGambit")
    for target in targets:
        log = tests / (target + "-build.log")
        source = log.read_text("utf-8-sig", errors="replace")
        check(re.search(r"(?m)^Result: Succeeded\b", source), f"Build failed or missing result in {log}")
        check(not re.search(r"(?i)\berror (?:C|LNK|MSB)\d{3,5}\b", source), f"Build error in {log}")
        inputs.append(log)
    results = tests / "Automation" / "index.json"
    report = load(results)
    check(report["succeeded"] >= 108 and not any(report[k] for k in ("failed", "notRun", "succeededWithWarnings")),
          f"Incomplete or failed automation in {results}")
    tests_ok = [t["fullTestPath"] for t in report["tests"] if t["state"] == "Success"]
    check(len(set(tests_ok)) == len(tests_ok) == report["succeeded"] == len(report["tests"]),
          "Missing or duplicated test results")
    inputs.append(results)
    for case in ("RiseAndHold", "FinaleCrowd", "SplitShieldLoss", "NumberBadgeRows", "CriticalColumn",
                 "NumberMeterClearance", "NumberSharedMeters", "NumberBetweenRows", "VitalsMiddleColumn",
                 "SubtotalFreeze", "CrowdedBoss", "OwnerColumn", "ThreeFocusLanes", "FocusHandover", "NumberSubtotal", "PeriodicColumns"):
        check("ElyGambit.Contract.UI." + case in tests_ok, "Missing HUD coverage: " + case)
    for case in ("GAS.LaunchClock", "Presentation.ContactClock"):
        check("ElyGambit.Contract." + case in tests_ok, "Missing flight timing coverage: " + case)
    directory = Path(__file__).resolve().parent
    catalog = set(load(directory / "Campaign/Catalog.json"))
    catalog.update({"Tables/CT_UnitGrowth", "Tables/DT_UnitStats", "Tables/DT_CampaignStages",
                    "Tables/DT_EnemyFormations", "Tables/DT_StigmataCatalog",
                    "Runs/DA_Run_MainCampaign", "Config/DA_GameConfig_Default"})
    bindings = load(directory / "Presentation/Cues.json")
    cues = set(bindings)
    log = tests / "automation.log"
    runtime = log.read_text("utf8", errors="replace")
    catalog_size = len(catalog)
    check(f"Catalog DataValidation disk={catalog_size} checked={catalog_size} valid={catalog_size} "
          "invalid=0 skipped=0 warnings=0" in runtime, "Missing full DataValidation receipt")
    check(f"Validated {len(cues)} notifications / " in runtime, "Incomplete cue validation")
    inputs.append(log)
    root = directory.parents[1]
    files = []
    notify_names = {entry["asset"] for entry in bindings.values()}
    check(len(notify_names) == len(cues), "More than one cue mapped to the same notification")
    # Detect orphan or duplicated packages too. A successful expected-name loop alone cannot do this.
    for subtree, names in (("Data", catalog), ("FX/GameplayCues", notify_names)):
        depot = root / "Content/Blueprints" / subtree
        packages = list(depot.rglob("*.uasset"))
        actual = {f.relative_to(depot).with_suffix("").as_posix() for f in packages}
        check(actual == names and len(actual) == len(packages),
              f"{depot}: missing {names-actual}, unexpected {actual-names}")
        files.extend(packages)
    files.extend((directory / "Campaign").glob("*.json"))
    files.append(directory / "Presentation/Cues.json")
    inventory = phase / "inventory.json"
    inventory.write_text(json.dumps({p.relative_to(root).as_posix(): sha256(p.read_bytes()).hexdigest()
                                     for p in sorted(files)}, indent=2) + "\n", encoding="utf8")
    inputs.append(inventory)
    campaign = records / "campaign.txt"
    cue_log = records / cue_file
    inputs.extend([campaign, cue_log])
    return {"checks": checks, "architecture_zero": len(metrics), "source_contract": source_contract(root),
            "development_targets": targets,
            "content_packages": len(catalog) + len(cues), "valid_catalog_assets": catalog_size,
            "automation_passed": report["succeeded"], "campaign_mcp_verified": verified(campaign, catalog),
            "cue_mcp_verified": verified(cue_log, cues), "duration_seconds": report["totalDuration"],
            "source_sha256": {name: sha256((directory / name).read_bytes()).hexdigest() for name in (
                "Campaign/Catalog.json", "Campaign/DA_GameConfig_Default.json", "Presentation/Cues.json")},
            "receipt_sha256": {p.relative_to(phase).as_posix(): sha256(p.read_bytes()).hexdigest() for p in inputs}}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("phase", type=Path)
    parser.add_argument("--checks", default="Checks")
    parser.add_argument("--data", default="Data")
    parser.add_argument("--cues", default="cues.txt")
    args = parser.parse_args()
    result = collect(args.phase, args.checks, args.data, args.cues)
    (args.phase / "gate.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    print(args.phase, {k: v for k, v in result.items() if k != "receipt_sha256"})
