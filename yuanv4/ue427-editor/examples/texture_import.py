"""Fixed new texture fixture for a marked disposable host; UE embedded Python 3.7.
UE427_TEXTURE_PHASE=import|verify, UE427_TEXTURE_SOURCE=<absolute .png>.
Writes only /Game/SkillTexture/T_SkillTexture in import phase. Never retries/overwrites.
"""
import hashlib
import json
import os
import traceback

PACKAGE = "/Game/SkillTexture/T_SkillTexture"
OBJECT = PACKAGE + ".T_SkillTexture"


def task(data):
    # Unreal is supplied only by the embedded Editor interpreter.
    unreal = __import__("unreal")
    data["engine_version"] = unreal.SystemLibrary.get_engine_version()
    if not data["engine_version"].startswith("4.27"):
        raise RuntimeError("Requires 4.27")
    project_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    with open(os.path.join(project_dir, "SkillSmokeHost.txt"), encoding="ascii") as stream:
        if stream.read().strip() != "UE427_SKILL_SMOKE_DISPOSABLE":
            raise RuntimeError("Requires disposable host marker")
    phase = os.environ.get("UE427_TEXTURE_PHASE", "")
    source = os.environ.get("UE427_TEXTURE_SOURCE", "")
    if phase not in ("import", "verify"):
        raise RuntimeError("Explicit import or verify phase required")
    if not os.path.isabs(source) or not os.path.isfile(source) or not source.lower().endswith(".png"):
        raise RuntimeError("Explicit existing absolute PNG source required")
    with open(source, "rb") as stream:
        data["input"] = {"path": source, "sha256": hashlib.sha256(stream.read()).hexdigest()}
    data["phase"] = phase
    library = unreal.EditorAssetLibrary
    if phase == "import":
        for name in ("does_asset_exist", "save_loaded_asset", "load_asset"):
            if not callable(getattr(library, name, None)):
                raise RuntimeError("Missing EditorAssetLibrary." + name)
        package_file = os.path.join(project_dir, "Content", "SkillTexture", "T_SkillTexture.uasset")
        if library.does_asset_exist(OBJECT) or os.path.exists(package_file):
            raise RuntimeError("Target already exists; inspect state, do not retry import")
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        if not callable(getattr(tools, "import_asset_tasks", None)):
            raise RuntimeError("Missing AssetTools.import_asset_tasks")
        job = unreal.AssetImportTask()
        for key, value in (("filename", source), ("destination_path", "/Game/SkillTexture"),
                           ("destination_name", "T_SkillTexture"), ("automated", True),
                           ("replace_existing", False), ("save", False)):
            job.set_editor_property(key, value)
        # No implicit saving; only the exact newly imported object is saved below.
        tools.import_asset_tasks([job])
        actual = list(job.get_editor_property("imported_object_paths"))
        data["imported_object_paths"] = actual
        data["modified"] = [PACKAGE] if actual else []
        if actual != [OBJECT]:
            raise RuntimeError("Unexpected import results; inspect partial state: " + repr(actual))
        texture = library.load_asset(OBJECT)
        if not isinstance(texture, unreal.Texture2D):
            raise RuntimeError("Imported object is not Texture2D")
        texture.set_editor_property("srgb", False)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        if not library.save_loaded_asset(texture, only_if_is_dirty=False):
            raise RuntimeError("Explicit save failed; inspect partial state before retry")
        data["saved"] = [PACKAGE]
    else:
        texture = library.load_asset(OBJECT)
    if not isinstance(texture, unreal.Texture2D) or texture.get_path_name() != OBJECT:
        raise RuntimeError("Wrong texture class/identity")
    if texture.get_editor_property("srgb") is not False:
        raise RuntimeError("sRGB did not persist")
    if texture.get_editor_property("compression_settings") != unreal.TextureCompressionSettings.TC_DEFAULT:
        raise RuntimeError("Compression did not persist")
    data["texture"] = {"object": texture.get_path_name(), "class": texture.get_class().get_path_name(),
                       "srgb": texture.get_editor_property("srgb"), "compression": "TC_DEFAULT"}
    data["verification"] = "fresh process disk load" if phase == "verify" else "memory + explicit save; requires independent verify"
    # UObject wrappers remain local to task(), released before interpreter shutdown.


def run():
    report = os.environ.get("UE427_TASK_REPORT", "")
    if not os.path.isabs(report) or os.path.exists(report):
        raise RuntimeError("New absolute UE427_TASK_REPORT required")
    data = {"schema": "ue427-python-task-v1", "status": "error", "requested_scope_complete": False,
            "errors": [], "modified": [], "saved": []}
    try:
        task(data)
        data["status"] = "ok"
        data["requested_scope_complete"] = True
    except Exception as exc:
        data["errors"].append(type(exc).__name__ + ": " + str(exc))
        data["traceback"] = traceback.format_exc()
    with open(report, "x", encoding="utf-8") as stream:
        json.dump(data, stream, indent=2, ensure_ascii=False)
    if data["status"] != "ok":
        raise RuntimeError("Texture task failed; inspect preserved report: " + report)


run()
