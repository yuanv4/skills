"""Failure injection only for disposable hosts; no asset reads/writes.
Terminates only its own Editor in premature-exit case; never use in a user project.
"""
import json
import os


def run():
    unreal = __import__("unreal")
    root = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    with open(os.path.join(root, "SkillSmokeHost.txt"), encoding="ascii") as stream:
        if stream.read().strip() != "UE427_SKILL_SMOKE_DISPOSABLE":
            raise RuntimeError("Requires disposable host")
    mode = os.environ["UE427_NEGATIVE_CASE"]
    report = os.environ["UE427_TASK_REPORT"]
    if mode == "missing":
        return
    if mode == "malformed":
        with open(report, "x") as stream:
            stream.write("{bad json")
        return
    data = {"schema": "ue427-python-task-v1", "status": "ok", "errors": [],
            "requested_scope_complete": True, "modified": [], "saved": []}
    if mode == "wrong-schema":
        data["schema"] = "wrong"
    if mode == "wrong-field-types":
        data["requested_scope_complete"] = "true"
    if mode == "incomplete":
        data["requested_scope_complete"] = False
    if mode == "error-status-exit0":
        data["status"] = "error"
        data["errors"] = ["Injected task error while Python returns normally"]
    if mode == "claims-write":
        data["modified"] = ["/Game/Outside"]
    with open(report, "x") as stream:
        json.dump(data, stream)
    if mode == "nonzero":
        raise RuntimeError("Injected nonzero UE task exit; report misleadingly says ok")
    if mode == "premature-exit":
        # Terminate ONLY this disposable process. CRT os._exit can deadlock in UE DLL teardown.
        import ctypes
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.GetCurrentProcess.restype = ctypes.c_void_p
        kernel.TerminateProcess.argtypes = [ctypes.c_void_p, ctypes.c_uint]
        if not kernel.TerminateProcess(kernel.GetCurrentProcess(), 3):
            raise RuntimeError("Self termination failed")


run()
