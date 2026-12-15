"""Check local UBT dependency declarations and report migration debt without loading UE."""
import argparse
import json
import re
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CORE = "ElyGambitCore"
GAMEPLAY = "ElyGambitGameplay"
VIEWS = {"ElyGambitPresentation", "ElyGambitUI"}
PATCH = "EGLivePatch"
BRIDGE = "ElyGambit"
ALLOWED = {
    CORE: set(),
    GAMEPLAY: {CORE},
    PATCH: {CORE},
    **{name: {CORE, GAMEPLAY} for name in VIEWS},
    BRIDGE: {CORE, GAMEPLAY, *VIEWS},
    "ElyGambitEditor": {CORE, GAMEPLAY, *VIEWS, PATCH, BRIDGE},
}
FORBIDDEN = {"UMG", "Slate", "SlateCore", "CommonUI", "CommonInput", "Niagara",
             "LevelSequence", "MovieScene", "MediaAssets", "ModelViewViewModel"}
METRICS = {
    "assetPaths": r"/Game/",
    "constructorFinders": r"\bFObjectFinder(?:Optional)?\b",
    "constructedWidgets": r"\bConstructWidget\s*<",
    "splitConfiguration": r"\bbUseSplitConfiguration\b",
    "deployedPiece": r"\bAEGDeployedPiece\b",
    "oldCombatActor": r"\bAEGDemoCombatUnit\b",
    "oldGameMode": r"\bAEG(?:Demo|Chess|Board)GameMode\b",
    "oldBoard": r"\bAEG(?:DeploymentBoard|Board|BoardSceneSettings)\b",
    "oldCardManager": r"\bAEGCardManager\b",
    "attachmentLifecycle": r"\b(?:AttachPiece|RestorePiece)\b",
    "oldSkillComponent": r"\bUEGHeroSkillComponent\b",
    "oldSkillBehavior": r"\b\w*EGHeroSkillBehavior\w*",
    "oldBossComponent": r"\bUEGCorruptionCombatComponent\b",
    "oldDamage": r"\bFEGCombatExecution\b",
    "oldPatchBranches": r"\b(?:FEGMenuEdition|U?EGMenuLiveWidget)\b",
    "friendTest": r"\bfriend\s+class\s+\w*Test\w*\b",
    "gameModeLookups": r"\bGetAuthGameMode\b",
    "heroKind": r"\bEEGHeroKind\b",
    "sourceEffect": r"\b\w*EGSourceEffect\w*",
    "oldAnimInstance": r"\b\w*EGChessAnimInstance\b",
    "nativeRenderer": r"\b\w*EGNativeRenderer\w*",
}


def check(final=False):
    errors, deps, counts = [], {}, Counter(dict.fromkeys(METRICS, 0))
    project = json.loads((ROOT / "ElyGambit.uproject").read_text(encoding="utf-8-sig"))
    plugins = {item["Name"] for item in project["Plugins"] if item.get("Enabled")}
    missing = {PATCH, "GameplayAbilities", "EnhancedInput", "CommonUI", "ModelViewViewModel", "Niagara"} - plugins
    if missing:
        errors.append(f"Plugins not enabled: {sorted(missing)}")
    registered = {item["Name"]: item["Type"] for item in project["Modules"]}
    if final:
        expected = ALLOWED.keys() - {BRIDGE, PATCH}
        if set(registered) != expected or len(project["Modules"]) != len(expected):
            errors.append(f"Final module list must be exactly {sorted(expected)}")
        if (ROOT / "Source" / BRIDGE).exists():
            errors.append("Legacy source directory still exists")
        descriptor = ROOT / "Plugins" / PATCH / f"{PATCH}.uplugin"
        if not descriptor.exists() or [m["Name"] for m in json.loads(
            descriptor.read_text(encoding="utf-8-sig"))["Modules"]] != [PATCH]:
            errors.append("Missing or inconsistent EGLivePatch plugin")
    for name in ALLOWED.keys() - {BRIDGE, PATCH}:
        if registered.get(name) != ("Editor" if name == "ElyGambitEditor" else "Runtime"):
            errors.append(f"{name}: check .uproject module registration")
    for root in [ROOT / "Source", ROOT / "Plugins" / PATCH / "Source"]:
        for build in sorted(root.rglob("*.Build.cs")):
            name = build.name.split(".")[0]
            rules = re.sub(r"//[^\n]*|/\*.*?\*/", "", build.read_text(encoding="utf-8-sig"), flags=re.S)
            modules = set(re.findall(r'"(\w+)"', rules))
            deps[name] = sorted(modules & ALLOWED.keys())
            forbidden = set(deps[name]) - ALLOWED.get(name, set())
            if name in {CORE, GAMEPLAY, PATCH}:
                forbidden |= modules & FORBIDDEN
            if name != "ElyGambitEditor":
                forbidden |= modules & {"UnrealEd", "UMGEditor", "KismetCompiler", "BlueprintGraph"}
            if name not in ALLOWED or forbidden or "CircularlyReferencedDependentModules" in rules:
                errors.append(f"{name}: check module boundary {sorted(forbidden)}")
        for path in root.rglob("*"):
            if path.suffix.lower() not in {".cpp", ".h", ".hpp", ".inl", ".cxx", ".cc"}:
                continue
            text = path.read_text(encoding="utf-8-sig")
            hits = {key: len(re.findall(regex, text)) for key, regex in METRICS.items()}
            if "Tests" in path.parts:
                if final:
                    for key, n in hits.items():
                        if n and key not in {"assetPaths", "gameModeLookups"}:
                            errors.append(f"{path.relative_to(ROOT)}: obsolete test dependency {key} x{n}")
                continue
            counts.update(hits)
            module = path.relative_to(root).parts[0]
            if module in {CORE, GAMEPLAY, PATCH, *VIEWS}:
                for key in ("assetPaths", "constructorFinders", "constructedWidgets", "heroKind", "sourceEffect", "oldAnimInstance"):
                    if hits[key]:
                        errors.append(f"{path.relative_to(ROOT)}: {key}")
                if module in {CORE, GAMEPLAY} and re.search(
                    r'^\s*#include\s*[<"](?:UI/|Presentation/|Blueprint/UserWidget|Niagara|Widgets/|CommonUI|LevelSequence)',
                    text, re.M
                ):
                    errors.append(f"{path.relative_to(ROOT)}: presentation dependency")
    for name in sorted(ALLOWED.keys() - deps.keys() - {BRIDGE}):
        errors.append(f"Missing {name}")
    if (ROOT / "Plugins/EGNativeRenderer").exists() or counts["nativeRenderer"]:
        errors.append("Native renderer still present")
    for metric in ("assetPaths", "constructorFinders", "splitConfiguration"):
        if counts[metric]:
            errors.append(f"Data migration regression: {metric} x{counts[metric]}")
    return {"localModuleReferences": deps, "nonTestTextMatches": counts, "errors": errors}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--final", action="store_true", help="Require final removal of the compatibility module and retired patterns")
    args = parser.parse_args()
    result = check(args.final)
    if args.final:
        if BRIDGE in result["localModuleReferences"]:
            result["errors"].append("Compatibility module still present")
        for key, count in result["nonTestTextMatches"].items():
            if key != "gameModeLookups" and count:
                result["errors"].append(f"{key}: {count}")
    print(json.dumps(result, indent=2))
    raise SystemExit(bool(result["errors"]))
