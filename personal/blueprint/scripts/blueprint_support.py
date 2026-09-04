"""Shared process, project and Windows filesystem helpers for blueprint tools."""

from __future__ import annotations

import ctypes
import hashlib
import json
import os
import subprocess
import tempfile
import time
import uuid
from contextlib import contextmanager
from pathlib import Path
from typing import ContextManager, Optional, Sequence


class BlueprintError(RuntimeError):
    pass


def resolve_full_path(value: str, base: Optional[Path] = None) -> Path:
    path = Path(value)
    if not path.is_absolute():
        path = (base or Path.cwd()) / path
    return path.resolve()


def resolve_project(value: str) -> dict:
    path = resolve_full_path(value)
    if not path.is_file():
        raise BlueprintError(f"project does not exist: {path}")
    if path.suffix.lower() != ".uproject":
        raise BlueprintError("project must have the .uproject extension")
    try:
        document = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise BlueprintError(f"could not read project: {path}: {exc}") from exc
    association = document.get("EngineAssociation")
    if not isinstance(association, str) or not association.strip():
        raise BlueprintError("project EngineAssociation is missing")
    return {"path": path, "root": path.parent, "association": association}


def registry_engine(association: str) -> Optional[str]:
    if os.name != "nt":
        return None
    try:
        import winreg
    except ImportError:
        return None
    key_name = association.strip("{}")
    locations = (
        (winreg.HKEY_CURRENT_USER, r"Software\Epic Games\Unreal Engine\Builds"),
        (winreg.HKEY_CURRENT_USER, r"Software\Epic Games\Unreal Engine\Installations"),
        (winreg.HKEY_LOCAL_MACHINE, r"Software\Epic Games\Unreal Engine\Builds"),
        (winreg.HKEY_LOCAL_MACHINE, r"Software\Epic Games\Unreal Engine\Installations"),
    )
    views = (0, getattr(winreg, "KEY_WOW64_64KEY", 0), getattr(winreg, "KEY_WOW64_32KEY", 0))
    seen = set()
    for hive, subkey in locations:
        for view in views:
            try:
                with winreg.OpenKey(hive, subkey, 0, winreg.KEY_READ | view) as key:
                    for index in range(winreg.QueryInfoKey(key)[1]):
                        name, value, _ = winreg.EnumValue(key, index)
                        if name.strip("{}").lower() == key_name.lower() and str(value) not in seen:
                            seen.add(str(value))
                            return str(value)
            except OSError:
                continue
    return None


def resolve_engine_root(association: str) -> Path:
    engine_root = association if Path(association).is_absolute() else registry_engine(association)
    if not engine_root:
        raise BlueprintError(
            f"could not resolve engine for EngineAssociation {association}; pass -EngineRoot or -EditorCmdPath"
        )
    root = resolve_full_path(engine_root)
    if not root.is_dir():
        raise BlueprintError(f"Unreal Engine root does not exist: {root}")
    return root


def _registry_engine(association: str) -> Optional[str]:
    return registry_engine(association)


def resolve_editor(override: Optional[str], association: str) -> Path:
    if override and override.strip():
        candidate = resolve_full_path(override)
        if not candidate.is_file():
            raise BlueprintError(f"EditorCmdPath does not exist: {candidate}")
        return candidate
    engine_root = association if Path(association).is_absolute() else registry_engine(association)
    if not engine_root:
        raise BlueprintError(
            f"could not resolve engine for EngineAssociation {association}; pass -EditorCmdPath"
        )
    root = Path(engine_root)
    for relative in (Path("Engine/Binaries/Win64/UE4Editor-Cmd.exe"), Path("Binaries/Win64/UE4Editor-Cmd.exe"), Path("Engine/Binaries/Win64/UnrealEditor-Cmd.exe"), Path("Binaries/Win64/UnrealEditor-Cmd.exe")):
        candidate = root / relative
        if candidate.is_file():
            return candidate.resolve()
    raise BlueprintError(f"UE4Editor-Cmd.exe was not found under {root}")


def invoke_process(executable: Path, arguments: Sequence[str], working_directory: Path, timeout_seconds: int):
    try:
        completed = subprocess.run(
            [str(executable), *[str(arg) for arg in arguments]],
            cwd=str(working_directory),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout_seconds,
            check=False,
        )
    except subprocess.TimeoutExpired as exc:
        raise BlueprintError(f"editor command timed out after {timeout_seconds} seconds") from exc
    return completed.returncode, completed.stdout, completed.stderr


def new_id() -> str:
    return uuid.uuid4().hex


@contextmanager
def interprocess_lock(name: str, timeout_seconds: int = 300) -> ContextManager[None]:
    """Serialize operations across Python and UE commandlet processes."""
    token = hashlib.sha256(name.encode("utf-8")).hexdigest()[:32]
    if os.name == "nt":
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel32.CreateMutexW.argtypes = [ctypes.c_void_p, ctypes.c_bool, ctypes.c_wchar_p]
        kernel32.CreateMutexW.restype = ctypes.c_void_p
        kernel32.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
        kernel32.WaitForSingleObject.restype = ctypes.c_uint32
        kernel32.ReleaseMutex.argtypes = [ctypes.c_void_p]
        kernel32.ReleaseMutex.restype = ctypes.c_bool
        kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
        kernel32.CloseHandle.restype = ctypes.c_bool

        handle = kernel32.CreateMutexW(None, False, f"Local\\N2CBlueprint-{token}")
        if not handle:
            raise BlueprintError(f"could not create operation mutex: {ctypes.get_last_error()}")
        try:
            milliseconds = min(max(timeout_seconds, 1) * 1000, 0xFFFFFFFE)
            result = kernel32.WaitForSingleObject(handle, milliseconds)
            if result == 0x00000102:
                raise BlueprintError(f"timed out waiting for operation lock: {name}")
            if result not in (0x00000000, 0x00000080):
                if result == 0xFFFFFFFF:
                    detail = str(ctypes.get_last_error())
                else:
                    detail = f"wait result {result:#x}"
                raise BlueprintError(f"could not acquire operation lock: {detail}")
            yield
        finally:
            kernel32.ReleaseMutex(handle)
            kernel32.CloseHandle(handle)
        return

    try:
        import fcntl
    except ImportError as exc:
        raise BlueprintError("interprocess locking is unavailable on this platform") from exc
    lock_path = Path(tempfile.gettempdir()) / f"N2CBlueprint-{token}.lock"
    lock_path.parent.mkdir(parents=True, exist_ok=True)
    with lock_path.open("a+") as lock_file:
        deadline = time.monotonic() + max(timeout_seconds, 1)
        while True:
            try:
                fcntl.flock(lock_file.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except BlockingIOError:
                if time.monotonic() >= deadline:
                    raise BlueprintError(f"timed out waiting for operation lock: {name}")
                time.sleep(0.05)
        try:
            yield
        finally:
            fcntl.flock(lock_file.fileno(), fcntl.LOCK_UN)


def project_commandlet_lock(project_root: Path, timeout_seconds: int = 300) -> ContextManager[None]:
    return interprocess_lock(f"project:{project_root.resolve()}", timeout_seconds)


def plugin_setup_lock(timeout_seconds: int = 300) -> ContextManager[None]:
    return interprocess_lock("global-plugin:N2CAssetExportLite", timeout_seconds)


def write_utf8(path: Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8", newline="")


def validate_json_result(result_path: Path) -> object:
    if not result_path.is_file():
        raise BlueprintError(f"commandlet did not create a result: {result_path}")
    try:
        return json.loads(result_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise BlueprintError(f"commandlet result is not valid JSON: {result_path}") from exc


def write_output_paths(result_path: Path, log_path: Optional[Path] = None) -> None:
    print(f"RESULT={result_path}")
    if log_path is not None:
        print(f"LOG={log_path}")


def _powershell(command: str, environment: dict[str, str]) -> subprocess.CompletedProcess[str]:
    try:
        return subprocess.run(
            ["pwsh", "-NoProfile", "-NonInteractive", "-Command", command],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
            env={**os.environ, **environment},
        )
    except FileNotFoundError as exc:
        raise BlueprintError("pwsh 7 is required for Junction operations") from exc


def create_junction(link: Path, target: Path) -> None:
    link.parent.mkdir(parents=True, exist_ok=True)
    if link.exists() or link.is_symlink():
        raise BlueprintError(f"overlay path already exists: {link}")
    if os.name == "nt":
        result = _powershell(
            "New-Item -ItemType Junction -Path $env:N2C_JUNCTION_LINK -Target $env:N2C_JUNCTION_TARGET | Out-Null",
            {"N2C_JUNCTION_LINK": str(link), "N2C_JUNCTION_TARGET": str(target)},
        )
        if result.returncode != 0:
            raise BlueprintError(f"could not create junction {link}: {result.stderr.strip() or result.stdout.strip()}")
    else:
        os.symlink(target, link, target_is_directory=True)


def remove_junction(path: Path) -> None:
    if not (path.exists() or path.is_symlink()):
        return
    if os.name == "nt":
        result = _powershell("Remove-Item -LiteralPath $env:N2C_JUNCTION_LINK", {"N2C_JUNCTION_LINK": str(path)})
        if result.returncode != 0 and (path.exists() or path.is_symlink()):
            raise BlueprintError(f"could not remove junction: {path}")
    else:
        path.unlink()


def git(repository: Path, arguments: Sequence[str]) -> str:
    completed = subprocess.run(
        ["git", "-C", str(repository), *arguments],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    if completed.returncode != 0:
        output = (completed.stdout + completed.stderr).strip()
        raise BlueprintError(f"git {' '.join(arguments)} failed: {output}")
    return completed.stdout.strip()
