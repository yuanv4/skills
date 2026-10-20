"""UE 4.27 Editor-only read probe. No asset mutations or external dependencies."""
import json
import os
import traceback


def run():
    report_path = os.environ.get("UE427_TASK_REPORT", "")
    if not os.path.isabs(report_path) or os.path.exists(report_path):
        raise RuntimeError("UE427_TASK_REPORT must be a new absolute file path")
    data = {"schema": "ue427-python-task-v1", "requested_scope_complete": False,
            "status": "error", "errors": [], "modified": [], "saved": [],
            "verification": "API read probe only; no rename/save or asset load performed"}
    try:
        # Provided by the embedded Editor interpreter, absent from host Python.
        unreal = __import__("unreal")
        data["engine_version"] = unreal.SystemLibrary.get_engine_version()
        if not data["engine_version"].startswith("4.27"):
            raise RuntimeError("Expected UE 4.27: " + data["engine_version"])
        sets = {
            "query": ["AssetRegistryHelpers.get_asset_registry", "EditorAssetLibrary.load_asset"],
            "rename": ["AssetToolsHelpers.get_asset_tools", "AssetRenameData",
                       "EditorAssetLibrary.load_asset", "EditorAssetLibrary.save_loaded_asset",
                       "EditorAssetLibrary.find_package_referencers_for_asset"],
            "texture_import": ["AssetToolsHelpers.get_asset_tools", "AssetImportTask",
                               "EditorAssetLibrary.does_asset_exist", "EditorAssetLibrary.save_loaded_asset"],
            "texture_verify": ["EditorAssetLibrary.load_asset", "Texture2D"]}
        selected = list(filter(None, os.environ.get("UE427_PROBE_SETS", "query").split(",")))
        if not selected or set(selected) - set(sets):
            raise RuntimeError("Unknown/empty capability sets: " + repr(selected))
        data["capability_sets"] = selected
        required = sorted({name for group in selected for name in sets[group]})
        # Explicit task symbols supplement only the selected capability sets.
        required.extend(filter(None, os.environ.get("UE427_PROBE_REQUIRED", "").split(",")))
        checks = {}
        for name in required:
            value = unreal
            for part in name.split("."):
                value = getattr(value, part, None)
            checks[name] = callable(value)
        if "rename" in selected or "texture_import" in selected:
            getter = getattr(getattr(unreal, "AssetToolsHelpers", None), "get_asset_tools", None)
            tools = getter() if callable(getter) else None
            method = "rename_assets" if "rename" in selected else "import_asset_tasks"
            checks["AssetTools." + method] = callable(getattr(tools, method, None))
            if "rename" in selected and "texture_import" in selected:
                checks["AssetTools.import_asset_tasks"] = callable(getattr(tools, "import_asset_tasks", None))
        if "query" in selected:
            registry_getter = getattr(getattr(unreal, "AssetRegistryHelpers", None), "get_asset_registry", None)
            registry = registry_getter() if callable(registry_getter) else None
            checks["AssetRegistry instance"] = registry is not None
        data["available"] = checks
        data["errors"] = ["Required capability unavailable: " + name
                          for name in sorted(checks) if not checks[name]]
        data["status"] = "error" if data["errors"] else "ok"
        data["requested_scope_complete"] = not data["errors"]
    except Exception as exc:
        data["errors"].append(type(exc).__name__ + ": " + str(exc))
        data["traceback"] = traceback.format_exc()
    try:
        with open(report_path, "x", encoding="utf-8") as stream:
            json.dump(data, stream, indent=2, ensure_ascii=False)
    except (OSError, ValueError) as exc:
        raise RuntimeError("Cannot write completion report: " + report_path + ": " + str(exc)) from exc
    if data["status"] != "ok":
        raise RuntimeError("Probe failed; inspect report: " + report_path + ": " + "; ".join(data["errors"]))


run()
