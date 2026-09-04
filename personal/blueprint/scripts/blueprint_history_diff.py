"""Compare one blueprint package between two Git revisions."""

from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import time
from pathlib import Path
from typing import Any, Callable, Optional, TypeVar

from blueprint_diff import compare_asset_documents
from blueprint_inspect import run as run_inspect
from blueprint_support import (
    BlueprintError,
    create_junction,
    git,
    new_id,
    remove_junction,
    resolve_project,
    validate_json_result,
    write_output_paths,
    write_utf8,
)


_Result = TypeVar("_Result")


def target_asset_file(package_path: str) -> str:
    normalized = package_path.strip()
    if not normalized.lower().startswith("/game/"):
        raise BlueprintError("Target must be a /Game package path, for example /Game/UI/BP_Menu")
    relative = normalized[6:]
    if not relative or relative.lower().endswith(".uasset"):
        raise BlueprintError("Target must be a package path without the .uasset extension")
    return f"Content/{relative}.uasset"


def resolve_revision(repository: Path, revision: str) -> str:
    return git(repository, ["rev-parse", "--verify", f"{revision}^{{commit}}"])


def assert_asset_exists(repository: Path, revision: str, asset_file: str) -> None:
    git(repository, ["cat-file", "-e", f"{revision}:{asset_file}"])


def sidecar_paths(path: str) -> list[str]:
    base, _ = os.path.splitext(path)
    return [path, f"{base}.uexp", f"{base}.ubulk"]


def _timed(timings: dict[str, int], name: str, function: Callable[..., _Result], *args: Any) -> _Result:
    timer = time.perf_counter()
    result = function(*args)
    timings[name] = int((time.perf_counter() - timer) * 1000)
    return result


def new_snapshot(repository: Path, snapshot: Path, revision: str, asset_file: str) -> Path:
    git(repository, ["worktree", "add", "--detach", "--no-checkout", str(snapshot), revision])
    try:
        paths = sidecar_paths(asset_file)
        git(snapshot, ["sparse-checkout", "init", "--no-cone"])
        git(snapshot, ["sparse-checkout", "set", "--no-cone", "--", *paths])
        git(snapshot, ["checkout", "--force", revision])
        git(snapshot, ["lfs", "pull", f"--include={','.join(paths)}"])
        return snapshot / "Content"
    except Exception:
        try:
            git(repository, ["worktree", "remove", "--force", str(snapshot)])
        except Exception as cleanup_error:
            print(f"warning: failed to clean snapshot {snapshot}: {cleanup_error}", file=sys.stderr)
        raise


def add_fallback_entries(source: Path, overlay: Path, excluded: set[str], junctions: list[Path]) -> None:
    if not source.is_dir():
        return
    overlay.mkdir(parents=True, exist_ok=True)
    for entry in source.iterdir():
        if entry.name in excluded:
            continue
        target = overlay / entry.name
        if entry.is_dir():
            create_junction(target, entry)
            junctions.append(target)
        else:
            os.link(entry, target)


def new_content_overlay(overlay_root: Path, current_content: Path, snapshot_content: Path, asset_file: str) -> dict:
    overlay_root.mkdir(parents=True, exist_ok=True)
    relative = asset_file[len("Content/") :]
    segments = relative.split("/")
    asset_name = segments[-1]
    asset_directory = relative[: -len(asset_name)]
    sidecars = sidecar_paths(asset_name)
    source = current_content
    overlay = overlay_root
    directory_segments = segments[:-1]
    junctions: list[Path] = []

    for segment in directory_segments:
        add_fallback_entries(source, overlay, {segment}, junctions)
        source = source / segment
        overlay = overlay / segment
        overlay.mkdir(parents=True, exist_ok=True)

    add_fallback_entries(source, overlay, set(sidecars), junctions)
    for sidecar in sidecars:
        snapshot_file = snapshot_content / asset_directory / sidecar
        if snapshot_file.is_file():
            shutil.copyfile(snapshot_file, overlay / sidecar)
    return {"path": overlay_root, "junctions": junctions}


def remove_content_overlay(overlay: Optional[dict]) -> None:
    if not overlay:
        return
    junctions: list[Path] = overlay["junctions"]
    errors: list[str] = []
    for junction in sorted(junctions, key=lambda item: len(str(item)), reverse=True):
        if not (junction.exists() or junction.is_symlink()):
            continue
        try:
            remove_junction(junction)
        except (BlueprintError, OSError) as exc:
            errors.append(f"{junction}: {exc}")
    root = overlay["path"]
    if root.exists():
        try:
            shutil.rmtree(root)
        except OSError as exc:
            errors.append(f"{root}: {exc}")
    if errors:
        raise BlueprintError("could not clean content overlay: " + "; ".join(errors))


def new_analysis_host(host_root: Path, source_project: Path, content_root: Path) -> Path:
    host_root.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source_project, host_root / source_project.name)
    source_root = source_project.parent
    for name in ("Binaries", "Config", "Plugins"):
        target = source_root / name
        if target.is_dir():
            create_junction(host_root / name, target)
    create_junction(host_root / "Content", content_root)
    return host_root / source_project.name


def remove_analysis_host(host_root: Path) -> None:
    if not host_root.exists():
        return
    errors: list[str] = []
    for name in ("Content", "Plugins", "Config", "Binaries"):
        link = host_root / name
        if link.exists() or link.is_symlink():
            try:
                remove_junction(link)
            except Exception as exc:
                errors.append(f"{link}: {exc}")
    try:
        shutil.rmtree(host_root)
    except OSError as exc:
        errors.append(f"{host_root}: {exc}")
    if errors:
        raise BlueprintError("could not clean analysis host: " + "; ".join(errors))


def invoke_inspect(project: Path, package_path: str, editor: Optional[str], timeout: int, log: bool) -> dict:
    inspect_arguments = argparse.Namespace(
        project=str(project), operation="inspect", target=package_path, graph=None, kind=None,
        reverse=False, limit=50, editor_cmd_path=editor, timeout_seconds=timeout, log=log,
    )
    return run_inspect(inspect_arguments)


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project")
    parser.add_argument("base")
    parser.add_argument("head")
    parser.add_argument("target")
    parser.add_argument("-EditorCmdPath", "--editor-cmd-path", dest="editor_cmd_path")
    parser.add_argument("-TimeoutSeconds", "--timeout-seconds", type=int, default=300)
    parser.add_argument("-Log", "--log", action="store_true", help="创建并输出本次操作的日志文件")
    return parser


def run(arguments: argparse.Namespace) -> int:
    if arguments.timeout_seconds < 1 or arguments.timeout_seconds > 2147483:
        raise BlueprintError("TimeoutSeconds must be between 1 and 2147483")
    project = resolve_project(arguments.project)
    repository = project["root"]
    asset_file = target_asset_file(arguments.target)
    base_revision = resolve_revision(repository, arguments.base)
    head_revision = resolve_revision(repository, arguments.head)
    if base_revision == head_revision:
        raise BlueprintError(
            "diff base and head resolve to the same commit; use inspect for current asset analysis"
        )
    assert_asset_exists(repository, base_revision, asset_file)
    assert_asset_exists(repository, head_revision, asset_file)

    identifier = new_id()
    temporary_root = repository / "Saved" / "N2C" / "Temp" / f"n2c-blueprint-diff-{identifier}"
    result_path = repository / "Saved" / "N2C" / "Results" / f"diff-{identifier}.json"
    log_enabled = getattr(arguments, "log", False)
    log_path = repository / "Saved" / "Logs" / "N2C" / f"diff-{identifier}.log"
    temporary_root.mkdir(parents=True, exist_ok=True)
    result_path.parent.mkdir(parents=True, exist_ok=True)
    if log_enabled:
        log_path.parent.mkdir(parents=True, exist_ok=True)
    base_snapshot, head_snapshot = temporary_root / "base", temporary_root / "head"
    base_host, head_host = temporary_root / "host-base", temporary_root / "host-head"
    base_overlay_root, head_overlay_root = temporary_root / "overlay-base", temporary_root / "overlay-head"
    base_overlay = head_overlay = None
    timings: dict[str, int] = {}
    try:
        base_content = _timed(timings, "base_materialize_ms", new_snapshot, repository, base_snapshot, base_revision, asset_file)
        head_content = _timed(timings, "head_materialize_ms", new_snapshot, repository, head_snapshot, head_revision, asset_file)
        timer = time.perf_counter()
        base_overlay = new_content_overlay(base_overlay_root, repository / "Content", base_content, asset_file)
        base_host_project = new_analysis_host(base_host, project["path"], base_overlay["path"])
        timings["base_overlay_ms"] = int((time.perf_counter() - timer) * 1000)
        base_inspect = _timed(timings, "base_inspect_ms", invoke_inspect, base_host_project, arguments.target, arguments.editor_cmd_path, arguments.timeout_seconds, False)
        timer = time.perf_counter()
        head_overlay = new_content_overlay(head_overlay_root, repository / "Content", head_content, asset_file)
        head_host_project = new_analysis_host(head_host, project["path"], head_overlay["path"])
        timings["head_overlay_ms"] = int((time.perf_counter() - timer) * 1000)
        head_inspect = _timed(timings, "head_inspect_ms", invoke_inspect, head_host_project, arguments.target, arguments.editor_cmd_path, arguments.timeout_seconds, False)
        timer = time.perf_counter()
        base_asset = base_inspect["document"].get("asset", {})
        head_asset = head_inspect["document"].get("asset", {})
        changes = compare_asset_documents(arguments.target, base_asset, head_asset)
        timings["diff_ms"] = int((time.perf_counter() - timer) * 1000)
        summary = {"added": 0, "removed": 0, "modified": 0, "total": len(changes)}
        for change in changes:
            summary[change["kind"]] = summary.get(change["kind"], 0) + 1
        document = {
            "schema_version": 1,
            "operation": "diff",
            "target": arguments.target,
            "dependency_resolution": "current-content-fallback",
            "base": {"revision": base_revision, "asset": base_asset},
            "head": {"revision": head_revision, "asset": head_asset},
            "summary": summary,
            "timings_ms": timings,
            "changes": changes,
        }
        write_utf8(result_path, json.dumps(document, ensure_ascii=False, separators=(",", ":")))
        validate_json_result(result_path)
        if log_enabled:
            write_utf8(log_path, f"base={base_revision}\r\nhead={head_revision}\r\ntarget={arguments.target}\r\ntimings_ms={json.dumps(timings, separators=(',', ':'))}")
        write_output_paths(result_path, log_path if log_enabled else None)
        return 0
    except Exception as exc:
        # Preserve full commandlet diagnostics without flooding the caller's terminal.
        log_path.parent.mkdir(parents=True, exist_ok=True)
        write_utf8(
            log_path,
            f"base={base_revision}\r\nhead={head_revision}\r\ntarget={arguments.target}\r\n"
            f"timings_ms={json.dumps(timings, separators=(',', ':'))}\r\n\r\nerror:\r\n{exc}\r\n",
        )
        raise BlueprintError(f"diff failed; see {log_path}") from exc
    finally:
        cleanup_errors: list[str] = []
        for cleanup in (
            lambda: remove_analysis_host(head_host),
            lambda: remove_analysis_host(base_host),
            lambda: remove_content_overlay(head_overlay),
            lambda: remove_content_overlay(base_overlay),
        ):
            try:
                cleanup()
            except (BlueprintError, OSError) as exc:
                cleanup_errors.append(str(exc))
        for snapshot in (head_snapshot, base_snapshot):
            if snapshot.exists():
                try:
                    git(repository, ["worktree", "remove", "--force", str(snapshot)])
                except Exception as exc:
                    cleanup_errors.append(f"{snapshot}: {exc}")
        try:
            temporary_root.rmdir()
        except Exception as exc:
            cleanup_errors.append(f"{temporary_root}: {exc}")
        for cleanup_error in cleanup_errors:
            print(f"warning: cleanup failed: {cleanup_error}", file=sys.stderr)


def main(argv: list[str] | None = None) -> int:
    try:
        return run(_parser().parse_args(argv))
    except BlueprintError as exc:
        print(str(exc), file=sys.stderr)
        return 64
    except Exception as exc:
        print(str(exc), file=sys.stderr)
        return 64


if __name__ == "__main__":
    raise SystemExit(main())
