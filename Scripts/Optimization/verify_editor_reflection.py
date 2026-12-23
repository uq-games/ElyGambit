"""Read-only startup check for Python names after the editor module split.

Run with UnrealEditor -ExecutePythonScript=<this file>. The official MCP
toolsets do not expose the generated Python namespace itself. No assets are
created, edited or saved by this narrowly scoped fallback.
"""
import json
from pathlib import Path
import unreal

checks = {
    "EGAnimationAuthoringLibrary": ("reference_bone_names", "create_source_animation"),
    "EGAnimationEditLibrary": ("export_track_document", "import_track_document"),
    "EGAnimationRetargetLibrary": (),
    "EGCombatAuthoringLibrary": ("create_action_montage",),
    "EGContentMaintenanceLibrary": ("repair_references",),
    "EGElysiaNativeAuthoringLibrary": (),
    "EGSourceMeshColorLibrary": (),
    "EGWidgetEditorLibrary": ("build_widget_assets", "widget_screen_position"),
}
report = {"scope": "Python reflection only; no asset writes", "checks": [], "errors": []}
for name, methods in checks.items():
    cls = getattr(unreal, name, None)
    if cls is None:
        report["errors"].append(f"Missing Python class: {name}")
        continue
    class_path = cls.static_class().get_path_name()
    expected_module = "ElyGambit" if name == "EGWidgetEditorLibrary" else "ElyGambitEditor"
    if class_path != f"/Script/{expected_module}.{name}":
        report["errors"].append(f"Unexpected class path: {class_path}")
    for method in methods:
        if not callable(getattr(cls, method, None)):
            report["errors"].append(f"Missing Python method: {name}.{method}")
    report["checks"].append({"name": name, "class_path": class_path, "methods": methods})
report["result"] = "FAIL" if report["errors"] else "PASS"
folder = Path(unreal.Paths.project_saved_dir()) / "DeepOptimization20261028-1111"
folder.mkdir(parents=True, exist_ok=True)
(folder / "python-reflection.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
if report["errors"]:
    raise RuntimeError("; ".join(report["errors"]))
unreal.log("ElyGambit editor Python reflection verification PASS")
