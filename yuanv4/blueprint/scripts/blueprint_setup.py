"""Install and verify the global N2CAssetExportLite UE4.27 plugin."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import uuid
from pathlib import Path
from typing import Any

from blueprint_support import BlueprintError, plugin_setup_lock, resolve_engine_root, resolve_project

_PLUGIN_NAME = "N2CAssetExportLite"


def skill_root() -> Path:
    return Path(__file__).resolve().parents[1]


def plugin_source() -> Path:
    path = skill_root() / "plugin-source" / _PLUGIN_NAME
    if not (path / f"{_PLUGIN_NAME}.uplugin").is_file():
        raise BlueprintError(f"plugin source is missing: {path}")
    return path


def read_json(path: Path) -> dict[str, Any]:
    try:
        document = json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, json.JSONDecodeError) as exc:
        raise BlueprintError(f"could not read JSON metadata: {path}: {exc}") from exc
    if not isinstance(document, dict):
        raise BlueprintError(f"JSON metadata must be an object: {path}")
    return document


def engine_metadata(engine_root: Path) -> dict[str, Any]:
    build_path = engine_root / "Engine" / "Build" / "Build.version"
    try:
        document = read_json(build_path)
    except BlueprintError as exc:
        return {"version": "unknown", "build_version_path": str(build_path), "error": str(exc)}
    parts = [document.get(key) for key in ("MajorVersion", "MinorVersion", "PatchVersion")]
    version = ".".join(str(part) for part in parts if isinstance(part, int))
    return {
        "version": version or "unknown",
        "build_version_path": str(build_path),
        "changelist": document.get("Changelist"),
        "branch_name": document.get("BranchName"),
    }


def plugin_metadata(plugin_path: Path) -> dict[str, Any]:
    document = read_json(plugin_path / f"{_PLUGIN_NAME}.uplugin")
    return {
        "version": str(document.get("VersionName", "unknown")),
        "uplugin_path": str(plugin_path / f"{_PLUGIN_NAME}.uplugin"),
    }


def file_sha256(path: Path) -> str:
    digest = hashlib.sha256()
    digest.update(path.read_bytes())
    return digest.hexdigest()


def _plugins_array_end(document_text: str) -> int:
    marker = '"Plugins"'
    marker_index = document_text.find(marker)
    if marker_index < 0:
        raise BlueprintError("project has no Plugins array; add N2CAssetExportLite to the .uproject manually")
    start = document_text.find("[", marker_index)
    if start < 0:
        raise BlueprintError("project Plugins property is malformed")
    depth = 0
    in_string = False
    escaped = False
    for index in range(start, len(document_text)):
        character = document_text[index]
        if in_string:
            if escaped:
                escaped = False
            elif character == "\\":
                escaped = True
            elif character == '"':
                in_string = False
            continue
        if character == '"':
            in_string = True
        elif character == "[":
            depth += 1
        elif character == "]":
            depth -= 1
            if depth == 0:
                return index
    raise BlueprintError("project Plugins array is malformed")


def ensure_project_plugin(project_path: Path, allow_mutation: bool = True) -> bool:
    try:
        text = project_path.read_text(encoding="utf-8-sig")
        document = json.loads(text)
    except (OSError, json.JSONDecodeError) as exc:
        raise BlueprintError(f"could not update project plugin list: {project_path}: {exc}") from exc
    plugins = document.get("Plugins")
    if not isinstance(plugins, list):
        raise BlueprintError("project Plugins property must be an array")
    for plugin in plugins:
        if isinstance(plugin, dict) and plugin.get("Name") == _PLUGIN_NAME:
            if plugin.get("Enabled") is False:
                raise BlueprintError(f"project explicitly disables {_PLUGIN_NAME}: {project_path}")
            return False

    end = _plugins_array_end(text)
    if not allow_mutation:
        raise BlueprintError(
            f"project does not declare {_PLUGIN_NAME}; refusing to modify {project_path} in no-project-mutation mode"
        )
    closing_line_start = text.rfind("\n", 0, end) + 1
    closing_indent = text[closing_line_start:end]
    item_indent = closing_indent + "\t"
    content_before_end = text[:end].rstrip()
    separator = "," if not content_before_end.endswith("[") else ""
    entry = (
        f"{separator}\n"
        f"{item_indent}{{\n"
        f"{item_indent}\t\"Name\": \"{_PLUGIN_NAME}\",\n"
        f"{item_indent}\t\"Enabled\": true\n"
        f"{item_indent}}}\n"
        f"{closing_indent}"
    )
    project_path.write_text(text[:end].rstrip() + entry + text[end:], encoding="utf-8", newline="")
    return True


def _files(path: Path) -> list[Path]:
    return sorted(item for item in path.rglob("*") if item.is_file() and "__pycache__" not in item.parts)


def source_hash(path: Path) -> str:
    digest = hashlib.sha256()
    for item in _files(path):
        digest.update(str(item.relative_to(path)).replace("\\", "/").encode("utf-8"))
        digest.update(item.read_bytes())
    return digest.hexdigest()


def manifest_path(plugin_path: Path) -> Path:
    return plugin_path / ".blueprint-manifest.json"


def read_manifest(plugin_path: Path) -> dict[str, Any] | None:
    try:
        return json.loads(manifest_path(plugin_path).read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return None


def engine_plugin_path(engine_root: Path) -> Path:
    return engine_root / "Engine" / "Plugins" / "Marketplace" / _PLUGIN_NAME


def editor_cmd_path(engine_root: Path) -> Path:
    path = engine_root / "Engine" / "Binaries" / "Win64" / "UE4Editor-Cmd.exe"
    if not path.is_file():
        raise BlueprintError(f"UE4Editor-Cmd.exe was not found: {path}")
    return path


def run_uat_path(engine_root: Path) -> Path:
    path = engine_root / "Engine" / "Build" / "BatchFiles" / "RunUAT.bat"
    if not path.is_file():
        raise BlueprintError(f"RunUAT.bat was not found: {path}")
    return path


def is_current(plugin_path: Path, source_digest: str, engine_version: str, plugin_version: str) -> bool:
    manifest = read_manifest(plugin_path)
    return bool(
        plugin_path.is_dir()
        and (plugin_path / f"{_PLUGIN_NAME}.uplugin").is_file()
        and (plugin_path / "Binaries" / "Win64" / f"UE4Editor-{_PLUGIN_NAME}.dll").is_file()
        and manifest
        and manifest.get("plugin") == _PLUGIN_NAME
        and manifest.get("plugin_version") == plugin_version
        and manifest.get("engine_version") == engine_version
        and manifest.get("source_sha256") == source_digest
    )


def build_plugin(engine_root: Path, source: Path) -> Path:
    run_uat = run_uat_path(engine_root)
    build_input_root = Path(tempfile.mkdtemp(prefix="blueprint-plugin-input-"))
    build_input = build_input_root / _PLUGIN_NAME
    package = Path(tempfile.mkdtemp(prefix="blueprint-plugin-"))
    shutil.copytree(source, build_input)
    try:
        command = [
            str(run_uat),
            "BuildPlugin",
            f"-Plugin={build_input / f'{_PLUGIN_NAME}.uplugin'}",
            f"-Package={package}",
            "-TargetPlatforms=Win64",
        ]
        completed = subprocess.run(
            command,
            cwd=str(engine_root),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
        )
        if completed.returncode != 0:
            output = (completed.stdout + "\n" + completed.stderr).strip()
            raise BlueprintError(f"plugin build failed with exit code {completed.returncode}:\n{output[-6000:]}")
        built = package / _PLUGIN_NAME
        if not built.is_dir():
            built = package
        if not (built / f"{_PLUGIN_NAME}.uplugin").is_file():
            raise BlueprintError(f"BuildPlugin completed without a packaged plugin: {package}")
        retained = Path(tempfile.mkdtemp(prefix="blueprint-plugin-package-")) / _PLUGIN_NAME
        shutil.copytree(built, retained)
        return retained
    finally:
        shutil.rmtree(package, ignore_errors=True)
        shutil.rmtree(build_input_root, ignore_errors=True)


def install_plugin(
    engine_root: Path,
    source: Path,
    engine_version: str,
    plugin_version: str,
    force: bool = False,
) -> tuple[Path, bool]:
    destination = engine_plugin_path(engine_root)
    digest = source_hash(source)
    if not force and is_current(destination, digest, engine_version, plugin_version):
        return destination, False

    packaged = build_plugin(engine_root, source)
    marketplace = destination.parent
    marketplace.mkdir(parents=True, exist_ok=True)
    staging = marketplace / f".{_PLUGIN_NAME}.staging-{uuid.uuid4().hex}"
    backup = marketplace / f".{_PLUGIN_NAME}.backup-{uuid.uuid4().hex}"
    shutil.move(str(packaged), str(staging))
    try:
        if destination.exists():
            destination.rename(backup)
        staging.rename(destination)
        manifest = {
            "skill": "blueprint",
            "plugin": _PLUGIN_NAME,
            "plugin_version": plugin_version,
            "engine_version": engine_version,
            "platform": "Win64",
            "source_sha256": digest,
        }
        manifest_path(destination).write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    except Exception:
        if destination.exists():
            shutil.rmtree(destination, ignore_errors=True)
        if backup.exists():
            backup.rename(destination)
        raise
    finally:
        shutil.rmtree(staging, ignore_errors=True)
    shutil.rmtree(backup, ignore_errors=True)
    return destination, True


def smoke_test(project: Path, engine_root: Path, timeout_seconds: int = 300) -> None:
    editor = editor_cmd_path(engine_root)
    probe_root = Path(tempfile.mkdtemp(prefix="blueprint-smoke-"))
    probe_project = probe_root / "BlueprintProbe.uproject"
    output = probe_root / "result.json"
    probe_project.write_text(
        json.dumps(
            {
                "FileVersion": 3,
                "EngineAssociation": str(engine_root),
                "Plugins": [{"Name": _PLUGIN_NAME, "Enabled": True}],
            }
        ),
        encoding="utf-8",
    )
    try:
        command = [
            str(editor),
            str(probe_project),
            "-run=N2CBlueprint",
            "-operation=find",
            "-target=__blueprint_setup_probe__",
            "-limit=1",
            f"-output={output}",
            "-unattended",
            "-nop4",
            "-nosplash",
        ]
        try:
            completed = subprocess.run(
                command,
                cwd=str(probe_root),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=timeout_seconds,
                check=False,
            )
        except subprocess.TimeoutExpired as exc:
            raise BlueprintError(f"plugin smoke test timed out after {timeout_seconds} seconds") from exc
        if completed.returncode != 0 or not output.is_file():
            diagnostic = (completed.stdout + "\n" + completed.stderr).strip()
            raise BlueprintError(f"N2CBlueprint smoke test failed with exit code {completed.returncode}:\n{diagnostic[-6000:]}")
        json.loads(output.read_text(encoding="utf-8"))
    finally:
        shutil.rmtree(probe_root, ignore_errors=True)


def ensure_plugin(
    project_value: str | Path,
    engine_root_value: str | None = None,
    force: bool = False,
    verify: bool = False,
    allow_project_mutation: bool = True,
    verify_only: bool = False,
) -> dict[str, Any]:
    project = resolve_project(str(project_value))
    engine_root = resolve_engine_root(engine_root_value) if engine_root_value else resolve_engine_root(project["association"])
    editor = editor_cmd_path(engine_root)
    source = plugin_source()
    engine = engine_metadata(engine_root)
    source_plugin = plugin_metadata(source)
    mutation_allowed = allow_project_mutation and not verify and not verify_only

    with plugin_setup_lock():
        project_changed = ensure_project_plugin(project["path"], allow_mutation=mutation_allowed)
        destination = engine_plugin_path(engine_root)
        if verify_only:
            if not destination.is_dir() or not (destination / f"{_PLUGIN_NAME}.uplugin").is_file():
                raise BlueprintError(f"plugin is not installed; VerifyOnly will not install {destination}")
            dll_path = destination / "Binaries" / "Win64" / f"UE4Editor-{_PLUGIN_NAME}.dll"
            if not dll_path.is_file():
                raise BlueprintError(f"plugin DLL is missing; VerifyOnly will not install {dll_path}")
            plugin_changed = False
        else:
            destination, plugin_changed = install_plugin(
                engine_root,
                source,
                engine["version"],
                source_plugin["version"],
                force=force,
            )
        smoke_status = "skipped"
        if plugin_changed or verify or verify_only:
            smoke_test(project["path"], engine_root)
            smoke_status = "passed"

    installed_plugin = plugin_metadata(destination)
    dll_path = destination / "Binaries" / "Win64" / f"UE4Editor-{_PLUGIN_NAME}.dll"
    return {
        "project": project["path"],
        "engine_root": engine_root,
        "editor": editor,
        "plugin": destination,
        "changed": plugin_changed or project_changed,
        "project_changed": project_changed,
        "plugin_changed": plugin_changed,
        "project_mutation": "enabled" if mutation_allowed else "disabled",
        "verify": verify or verify_only,
        "verify_only": verify_only,
        "smoke_test": smoke_status,
        "engine": engine,
        "plugin_metadata": installed_plugin,
        "source_sha256": source_hash(source),
        "installed_plugin_sha256": source_hash(destination),
        "dll_sha256": file_sha256(dll_path),
    }


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-Project", "--project", dest="project")
    parser.add_argument("-EngineRoot", "--engine-root", dest="engine_root")
    parser.add_argument("-Force", "--force", action="store_true")
    parser.add_argument("-Verify", "--verify", action="store_true")
    parser.add_argument("-VerifyOnly", "--verify-only", action="store_true")
    parser.add_argument("-NoProjectMutation", "--no-project-mutation", action="store_true")
    return parser


def main(argv: list[str] | None = None) -> int:
    try:
        arguments = _parser().parse_args(argv)
        result = ensure_plugin(
            arguments.project or discover_project(),
            arguments.engine_root,
            arguments.force,
            arguments.verify,
            allow_project_mutation=not arguments.no_project_mutation,
            verify_only=arguments.verify_only,
        )
        print(f"PROJECT={result['project']}")
        print(f"ENGINE={result['engine_root']}")
        print(f"EDITOR={result['editor']}")
        print(f"ENGINE_VERSION={result['engine']['version']}")
        print(f"PLUGIN={result['plugin']}")
        print(f"PLUGIN_VERSION={result['plugin_metadata']['version']}")
        print(f"SOURCE_SHA256={result['source_sha256']}")
        print(f"INSTALLED_PLUGIN_SHA256={result['installed_plugin_sha256']}")
        print(f"DLL_SHA256={result['dll_sha256']}")
        print(f"PROJECT_CHANGED={str(result['project_changed']).lower()}")
        print(f"PLUGIN_CHANGED={str(result['plugin_changed']).lower()}")
        print(f"PROJECT_MUTATION={result['project_mutation']}")
        print(f"VERIFY={str(result['verify']).lower()}")
        print(f"VERIFY_ONLY={str(result['verify_only']).lower()}")
        print(f"SMOKE_TEST={result['smoke_test']}")
        print(f"SETUP={'installed' if result['changed'] else 'already-installed'}")
        return 0
    except (BlueprintError, OSError, PermissionError) as exc:
        print(str(exc), file=sys.stderr)
        return 64


if __name__ == "__main__":
    raise SystemExit(main())
