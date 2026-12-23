"""Validate local module ownership, dependency declarations and asset references without loading UE."""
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
    "ElyGambitEditor": {CORE, GAMEPLAY, *VIEWS, PATCH},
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
    "friendClass": r"\bfriend\s+class\b",
    "legacyOverlay": r"\b\w*EG(?:OverlayWidgetController|PearlWidgetAssets|WidgetAuthoringServiceImpl)\w*",
    "legacyAssembly": r"\b(?:EGRunAssembly|EGSevenStageDefinition|LegacyAuto)\b",
    "legacyPlayerInput": r"\bIInputProcessor\b",
    "finderClasses": r"\bFClassFinder\b",
    "widgetFactories": r"\b(?:WidgetTree\s*->\s*ConstructWidget|NewObject\s*<\s*U(?:CanvasPanel|Button|Image|TextBlock|ProgressBar|SizeBox))\b",
    "friendTest": r"\bfriend\s+class\s+\w*Test\w*\b",
    "gameModeLookups": r"\bGetAuthGameMode\b",
    "heroKind": r"\bEEGHeroKind\b",
    "sourceEffect": r"\b\w*EGSourceEffect\w*",
    "oldAnimInstance": r"\b\w*EGChessAnimInstance\b",
    "nativeRenderer": r"\b\w*EGNativeRenderer\w*",
}


EDITOR = "ElyGambitEditor"
REQUIRED_BASES = {
    CORE: {
        **{f"UEG{name}DataAsset": "UPrimaryDataAsset" for name in ("GameConfig", "Hero", "Card", "Stigmata", "Run")},
        "UEGAbilitySet": "UPrimaryDataAsset",
    },
    GAMEPLAY: {
        "AEGCombatGameMode": "AGameModeBase",
        "AEGChessPlayerController": "APlayerController",
        "AEGChessBoard": "AActor",
        "AEGChessUnit": "ACharacter",
        "UEGRunRosterSubsystem": "UGameInstanceSubsystem",
        **{f"UEG{name}Subsystem": "U(?:Tickable)?WorldSubsystem"
           for name in ("BoardNavigation", "RunDirector", "Economy", "Stigmata", "Battle", "RunResource")},
        "UEGAttributeSet": "UAttributeSet",
        "UEGDamageExecutionCalculation": "UGameplayEffectExecutionCalculation",
        "UEGLocalAbility": "UGameplayAbility",
        "UEGGameplayAbility": "UEGLocalAbility",
    },
    "ElyGambitPresentation": {
        "UEGCombatAnimInstance": "UAnimInstance",
        "UAnimNotify_EGGameplayEvent": "UAnimNotify",
        "UEGAudioSubsystem": "UGameInstanceSubsystem",
        "UEGTransitionSubsystem": "UGameInstanceSubsystem",
        "UEGOpeningDirector": "UObject",
        "AEGSettlementDirector": "AActor",
    },
    "ElyGambitUI": {
        "UEGScreen": "UCommonActivatableWidget",
        "UEGRootLayoutWidget": "UUserWidget",
        "UEGViewModel": "UMVVMViewModelBase",
        **{f"UEG{name}ViewModel": "UEGViewModel" for name in (
            "Match", "Economy", "Hand", "UnitInspection", "Stigmata", "BattleStats", "BossStatus", "LivePatch")},
    },
    PATCH: {"UEGLivePatchSubsystem": "UGameInstanceSubsystem"},
}
REQUIRED_USAGE = {
    CORE: ["UE_DEFINE_GAMEPLAY_TAG", "UAssetManager::Get"],
    GAMEPLAY: ["UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy",
               "UAbilityTask_WaitGameplayEvent::WaitGameplayEvent", "IEGCombatDamageInterceptor",
               "PostGameplayEffectExecute", "IncomingTrueDamage", "IncomingHealing", "IncomingDamage"],
    "ElyGambitPresentation": ["UNiagaraFunctionLibrary", "UGameplayCueNotify"],
    "ElyGambitUI": ["UCommonActivatableWidgetStack", "BindWidget", "AddViewModelInstance",
                    "SetViewModelByClass", "UE_MVVM_SET_PROPERTY_VALUE"],
}


def check_implementation(sources, errors):
    for module, required in REQUIRED_BASES.items():
        implementation = "\n".join(sources.get(module, []))
        plain = re.sub(r"//[^\n]*|/\*.*?\*/", "", implementation, flags=re.S)
        for name, parent in required.items():
            definition = rf"\bclass\s+(?:\w+_API\s+)?{name}\s+(?:final\s*)?:\s*public\s+{parent}\b"
            if not re.search(definition, plain):
                errors.append(f"{module}: missing definition for {name} with expected base {parent}")
        for symbol in REQUIRED_USAGE.get(module, []):
            if symbol not in plain:
                errors.append(f"{module}: no production usage of {symbol}")


def check_assets(errors):
    config = json.loads((ROOT / "Scripts/Build/Campaign/DA_GameConfig_Default.json").read_text(encoding="utf-8-sig"))
    required = set("""
        RootLayout MainMenu ActionButton SettingsModal LivePatchModal OpeningLoadingOverlay CinematicOverlay
        BoardHUD HandCard ShopCard ShopDrawer UnitInspector BattleStatsDrawer StatisticEntry PauseMenu
        EncounterNotice DragFeedback UnitVitals DamageNumber StigmataChoiceModal
        EndgameRouteModal VictoryModal FailureModal SignetCard SignetShortcut
    """.split())
    screens = config.get("Screens", {})
    if required - screens.keys():
        errors.append(f"Missing screens: {sorted(required - screens.keys())}")
    for key, definition in screens.items():
        path = definition.get("refPath", "")
        package, _, class_name = path.partition(".")
        expected_name = f"WBP_{key}"
        if (not package.startswith("/Game/Blueprints/UI/") or ".." in package or
                Path(package).name != expected_name or class_name != f"{expected_name}_C" or
                not (ROOT / "Content" / (package[6:] + ".uasset")).is_file()):
            errors.append(f"Unresolved Designer class {key}: {path}")
    catalog = json.loads((ROOT / "Scripts/Build/Campaign/Catalog.json").read_text(encoding="utf-8-sig"))
    categories = Counter(entry["type"] for entry in catalog.values())
    for category, minimum in {"EGAbilitySet": 42, "EGHeroDataAsset": 21,
                              "EGStigmataDataAsset": 20, "EGCardDataAsset": 12}.items():
        if categories[category] < minimum:
            errors.append(f"Incomplete campaign catalog: {category} x{categories[category]}")
    for key in catalog:
        if not re.fullmatch(r"(?:AbilitySets|Heroes|Stigmata|Cards)/DA_\w+", key) or not (
            ROOT / "Content/Blueprints/Data" / f"{key}.uasset"
        ).is_file():
            errors.append(f"Unresolved primary asset: {key}")
    for path in ("Blueprints/Data/Config/DA_GameConfig_Default.uasset", "Blueprints/Data/Runs/DA_Run_MainCampaign.uasset",
                 "Blueprints/Data/Tables/DT_UnitStats.uasset", "Blueprints/Data/Tables/CT_UnitGrowth.uasset",
                 "Blueprints/Game/Sequences/LS_EG_BoardOpening.uasset", "Blueprints/Game/Sequences/LS_EG_Settlement.uasset",
                 "Blueprints/Data/Tables/DT_CampaignStages.uasset", "Blueprints/Data/Tables/DT_EnemyFormations.uasset",
                 "Blueprints/Data/Tables/DT_StigmataCatalog.uasset", "Assets/Maps/Gameplay/L_ElysianBoard_7x7.umap"):
        if not (ROOT / "Content" / path).is_file():
            errors.append(f"Missing campaign asset {path}")
    return {"designerClasses": len(screens), "primaryCatalog": dict(categories),
            "cueBlueprints": len(list((ROOT / "Content/Blueprints/FX/GameplayCues").rglob("GCN_*.uasset")))}


def check(final=False):
    sources = {}
    errors, deps, counts = [], {}, Counter(dict.fromkeys(METRICS, 0))
    project = json.loads((ROOT / "ElyGambit.uproject").read_text(encoding="utf-8-sig"))
    plugins = {item["Name"] for item in project["Plugins"] if item.get("Enabled")}
    missing = {PATCH, "GameplayAbilities", "EnhancedInput", "CommonUI", "ModelViewViewModel", "Niagara"} - plugins
    if missing:
        errors.append(f"Plugins not enabled: {sorted(missing)}")
    registered = {item["Name"]: item["Type"] for item in project["Modules"]}
    if final:
        if project.get("EngineAssociation") != "5.9":
            errors.append("Use the project UE 5.9 toolchain")
        expected = ALLOWED.keys() - {PATCH}
        for target in ("ElyGambit", EDITOR):
            path = ROOT / "Source" / f"{target}.Target.cs"
            text = path.read_text(encoding="utf-8-sig")
            names = set(re.findall(r'"(ElyGambit\w*)"', text))
            required = expected if target == EDITOR else expected - {EDITOR}
            if names != required or "EngineIncludeOrderVersion.Unreal5_9" not in text:
                errors.append(f"{target}: check the target module set and UE 5.9 include order")
        if set(registered) != expected or len(project["Modules"]) != len(expected):
            errors.append(f"Final module list must be exactly {sorted(expected)}")
        if (ROOT / "Source" / BRIDGE).exists():
            errors.append("Legacy source directory still exists")
        descriptor = ROOT / "Plugins" / PATCH / f"{PATCH}.uplugin"
        if not descriptor.exists() or [m["Name"] for m in json.loads(
            descriptor.read_text(encoding="utf-8-sig"))["Modules"]] != [PATCH]:
            errors.append("Missing or inconsistent EGLivePatch plugin")
    for name in ALLOWED.keys() - {PATCH}:
        if registered.get(name) != ("Editor" if name == "ElyGambitEditor" else "Runtime"):
            errors.append(f"{name}: check .uproject module registration")
    for root in [ROOT / "Source", ROOT / "Plugins" / PATCH / "Source"]:
        for build in sorted(root.rglob("*.Build.cs")):
            name = build.name.split(".")[0]
            rules = re.sub(r"//[^\n]*|/\*.*?\*/", "", build.read_text(encoding="utf-8-sig"), flags=re.S)
            modules = set(re.findall(r'"(\w+)"', rules))
            if name in deps:
                errors.append(f"Duplicate module definition: {name}")
            if final and not re.search(r"\bbUseUnity\s*=\s*false\s*;", rules):
                errors.append(f"{name}: require non-unity compilation")
            deps[name] = sorted(modules & (ALLOWED.keys() | {BRIDGE}))
            forbidden = set(deps[name]) - ALLOWED.get(name, set())
            if name in {CORE, GAMEPLAY, PATCH}:
                forbidden |= modules & FORBIDDEN
            if name != "ElyGambitEditor":
                forbidden |= modules & {"UnrealEd", "UMGEditor", "KismetCompiler", "BlueprintGraph"}
            if name not in ALLOWED or forbidden or "CircularlyReferencedDependentModules" in rules:
                errors.append(f"{name}: check module boundary {sorted(forbidden)}")
        for path in root.rglob("*"):
            if not path.is_file():
                continue
            if final and path.stem in {"EGSevenStageDefinition", "EGWidgets", "EGStigmataPanel",
                                       "EGMenuLiveWidget", "EGBoardSceneSettings", "EGCardManager"}:
                errors.append(f"Retired source file: {path.relative_to(ROOT)}")
            if path.suffix.lower() not in {".cpp", ".h", ".hpp", ".inl", ".cxx", ".cc"}:
                continue
            text = path.read_text(encoding="utf-8-sig")
            hits = {key: len(re.findall(regex, text)) for key, regex in METRICS.items()}
            module = path.relative_to(root).parts[0]
            if final and module in VIEWS:
                for line, source in enumerate(text.splitlines(), 1):
                    if match := re.search(r"\b(?:ULineBatchComponent|DrawLines|DrawDebug\w*)\b", source):
                        errors.append(f"{path.relative_to(ROOT)}:{line}: debug rendering {match[0]}")
            if "Tests" in path.parts:
                if final:
                    for key, n in hits.items():
                        if n and key != "gameModeLookups":
                            errors.append(f"{path.relative_to(ROOT)}: obsolete test dependency {key} x{n}")
                continue
            counts.update(hits)
            sources.setdefault(module, []).append(text)
            if module in {CORE, GAMEPLAY, PATCH, *VIEWS}:
                for key in ("assetPaths", "constructorFinders", "constructedWidgets", "heroKind", "sourceEffect", "oldAnimInstance"):
                    if hits[key]:
                        errors.append(f"{path.relative_to(ROOT)}: {key}")
                if module in {CORE, GAMEPLAY} and re.search(
                    r'^\s*#include\s*[<"](?:UI/|Presentation/|Blueprint/UserWidget|Niagara|Widgets/|CommonUI|LevelSequence)',
                    text, re.M
                ):
                    errors.append(f"{path.relative_to(ROOT)}: presentation dependency")
    for name in sorted(ALLOWED.keys() - deps.keys()):
        errors.append(f"Missing {name}")
    if (ROOT / "Plugins/EGNativeRenderer").exists() or counts["nativeRenderer"]:
        errors.append("Native renderer still present")
    for metric in ("assetPaths", "constructorFinders", "splitConfiguration"):
        if counts[metric]:
            errors.append(f"Data migration regression: {metric} x{counts[metric]}")
    assets = {}
    if final:
        for name, edges in deps.items():
            required = ALLOWED.get(name, set()) - {PATCH}
            if required - set(edges):
                errors.append(f"{name}: missing module dependencies {sorted(required - set(edges))}")
        for key, count in counts.items():
            if count:
                errors.append(f"{key}: {count}")
        check_implementation(sources, errors)
        assets = check_assets(errors)
        if not assets["cueBlueprints"]:
            errors.append("No project GameplayCue blueprints")
    return {"localModuleReferences": deps, "nonTestTextMatches": counts, "assets": assets, "errors": errors}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--final", action="store_true", help="Require final removal of the compatibility module and retired patterns")
    args = parser.parse_args()
    result = check(args.final)
    print(json.dumps(result, indent=2))
    raise SystemExit(bool(result["errors"]))
