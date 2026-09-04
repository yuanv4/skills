"""Read a blueprint asset through the UE4 N2CBlueprint commandlet."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from blueprint_support import BlueprintError, invoke_process, new_id, project_commandlet_lock, resolve_editor, resolve_project, validate_json_result, write_output_paths, write_utf8


_REF_KINDS = ("Hard", "Soft", "SearchableName", "HardManage", "SoftManage")
_FIND_KINDS = ("Blueprint", "WidgetBlueprint", "Enum", "Struct")


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project")
    parser.add_argument("operation", choices=("inspect", "find", "refs"))
    parser.add_argument("target")
    parser.add_argument("-Graph", "--graph", dest="graph")
    parser.add_argument("-Event", "--event", dest="event", help="输出指定自定义事件的稳定参数签名")
    parser.add_argument("-Summary", "--summary", action="store_true", help="输出适合大资产读取的紧凑摘要")
    parser.add_argument("-Kind", "--kind", dest="kind")
    parser.add_argument("-Reverse", "--reverse", action="store_true")
    parser.add_argument("-Limit", "--limit", type=int, default=50)
    parser.add_argument("-EditorCmdPath", "--editor-cmd-path", dest="editor_cmd_path")
    parser.add_argument("-TimeoutSeconds", "--timeout-seconds", type=int, default=300)
    parser.add_argument("-Log", "--log", action="store_true", help="创建并输出本次操作的日志文件")
    return parser


def _validate_arguments(arguments: argparse.Namespace, operation: str) -> None:
    if operation != "inspect" and arguments.graph is not None:
        raise BlueprintError("-Graph is only valid for inspect")
    if operation != "inspect" and getattr(arguments, "event", None) is not None:
        raise BlueprintError("-Event is only valid for inspect")
    if operation != "inspect" and getattr(arguments, "summary", False):
        raise BlueprintError("-Summary is only valid for inspect")
    if operation == "inspect" and arguments.kind is not None:
        raise BlueprintError("-Kind is only valid for find or refs")
    if operation != "refs" and arguments.reverse:
        raise BlueprintError("-Reverse is only valid for refs")
    if arguments.timeout_seconds < 1 or arguments.timeout_seconds > 2147483:
        raise BlueprintError("TimeoutSeconds must be between 1 and 2147483")
    if arguments.limit < 1 or arguments.limit > 10000:
        raise BlueprintError("Limit must be between 1 and 10000")
    if operation == "refs" and arguments.kind and arguments.kind not in _REF_KINDS:
        raise BlueprintError("refs -Kind must be Hard, Soft, SearchableName, HardManage, or SoftManage")
    if operation == "find" and arguments.kind and arguments.kind not in _FIND_KINDS:
        raise BlueprintError("find -Kind must be Blueprint, WidgetBlueprint, Enum, or Struct")


def _commandlet_arguments(project: dict, operation: str, arguments: argparse.Namespace, result_path: Path) -> list[str]:
    command = [
        str(project["path"]),
        "-run=N2CBlueprint",
        f"-operation={operation}",
        f"-target={arguments.target}",
        f"-output={result_path}",
    ]
    for option, value in (("graph", arguments.graph), ("kind", arguments.kind)):
        if value:
            command.append(f"-{option}={value}")
    if arguments.reverse:
        command.append("-reverse=true")
    if operation != "inspect":
        command.append(f"-limit={arguments.limit}")
    command.extend(("-unattended", "-nop4", "-nosplash"))
    return command


def _output_path(result_path: Path, suffix: str) -> Path:
    return result_path.with_name(f"{result_path.stem}-{suffix}.json")


def _graph_candidates(asset: dict) -> list[str]:
    candidates = asset.get("available_graphs", asset.get("graphs", []))
    return sorted(
        str(graph.get("name"))
        for graph in candidates
        if isinstance(graph, dict) and isinstance(graph.get("name"), str)
    )


def _validate_graph(document: object, graph: str | None) -> None:
    if not graph or not isinstance(document, dict):
        return
    asset = document.get("asset")
    if not isinstance(asset, dict) or asset.get("kind") not in ("Blueprint", "WidgetBlueprint"):
        return
    graphs = asset.get("graphs")
    if isinstance(graphs, list) and graphs:
        return
    candidates = _graph_candidates(asset)
    available = ", ".join(candidates) if candidates else "none"
    raise BlueprintError(f"-Graph {graph!r} matched no graph; available exact names: {available}")


def _data_pins(node: dict) -> list[dict]:
    parameters: list[dict] = []
    for pin in node.get("pins", []):
        if not isinstance(pin, dict) or pin.get("direction") != "output":
            continue
        pin_type = pin.get("type")
        if not isinstance(pin_type, dict) or pin_type.get("category") in ("exec", "delegate"):
            continue
        parameters.append({
            "position": len(parameters) + 1,
            "name": pin.get("name", ""),
            "direction": pin.get("direction"),
            "type": {
                "category": pin_type.get("category", ""),
                "container": pin_type.get("container", "None"),
                "type_path": pin_type.get("type_path", ""),
                "reference": bool(pin_type.get("reference", False)),
            },
        })
    return parameters


def event_signature(document: object, event: str) -> dict:
    if not isinstance(document, dict) or not isinstance(document.get("asset"), dict):
        raise BlueprintError("inspect result does not contain an asset")
    asset = document["asset"]
    matches: list[dict] = []
    for graph in asset.get("graphs", []):
        if not isinstance(graph, dict):
            continue
        for node in graph.get("nodes", []):
            if not isinstance(node, dict) or node.get("kind") != "Event":
                continue
            title = str(node.get("title", "")).split("\n", 1)[0]
            member = node.get("member") if isinstance(node.get("member"), dict) else {}
            if event.casefold() not in (title.casefold(), str(member.get("name", "")).casefold()):
                continue
            matches.append({
                "graph": graph.get("name", ""),
                "node_id": node.get("id", ""),
                "event": title,
                "parameters": _data_pins(node),
            })
    if not matches:
        raise BlueprintError(f"event {event!r} was not found in inspect result")
    return {
        "schema_version": 1,
        "operation": "event_signature",
        "asset": asset.get("package_path", ""),
        "query": event,
        "matches": matches,
    }


def inspect_summary(document: object) -> dict:
    if not isinstance(document, dict) or not isinstance(document.get("asset"), dict):
        raise BlueprintError("inspect result does not contain an asset")
    asset = document["asset"]
    graphs = asset.get("available_graphs", asset.get("graphs", []))
    return {
        "schema_version": 1,
        "operation": "inspect_summary",
        "asset": {
            key: asset.get(key, "")
            for key in ("package_path", "object_path", "name", "kind", "class_path", "parent_class_path")
        },
        "counts": {
            "variables": len(asset.get("variables", [])),
            "components": len(asset.get("components", [])),
            "graphs": len(graphs) if isinstance(graphs, list) else 0,
        },
        "graphs": [
            {"name": graph.get("name", ""), "kind": graph.get("kind", "")}
            for graph in graphs if isinstance(graph, dict)
        ],
    }


def run(arguments: argparse.Namespace) -> dict:
    project = resolve_project(arguments.project)
    operation = arguments.operation.lower()
    _validate_arguments(arguments, operation)

    editor = resolve_editor(arguments.editor_cmd_path, project["association"])
    result_directory = project["root"] / "Saved" / "N2C" / "Results"
    log_directory = project["root"] / "Saved" / "Logs" / "N2C"
    result_directory.mkdir(parents=True, exist_ok=True)
    identifier = new_id()
    result_path = result_directory / f"{operation}-{identifier}.json"
    log_path = log_directory / f"{operation}-{identifier}.log" if getattr(arguments, "log", False) else None
    if log_path is not None:
        log_directory.mkdir(parents=True, exist_ok=True)

    command = _commandlet_arguments(project, operation, arguments, result_path)

    with project_commandlet_lock(project["root"], arguments.timeout_seconds):
        exit_code, stdout, stderr = invoke_process(editor, command, project["root"], arguments.timeout_seconds)
    log = f"editor={editor}\r\noperation={operation}\r\nexit_code={exit_code}\r\n\r\n=== stdout ===\r\n{stdout}\r\n=== stderr ===\r\n{stderr}"
    if log_path is not None:
        write_utf8(log_path, log)
    if exit_code != 0:
        if log_path is not None:
            raise BlueprintError(f"commandlet failed with exit code {exit_code}; see {log_path}")
        diagnostic = "\n".join(part.strip() for part in (stdout, stderr) if part.strip())
        raise BlueprintError(
            f"commandlet failed with exit code {exit_code}"
            f"; output: {diagnostic or 'no stdout/stderr output'}"
        )
    document = validate_json_result(result_path)
    _validate_graph(document, getattr(arguments, "graph", None))
    summary_path = signature_path = None
    if getattr(arguments, "summary", False):
        summary_path = _output_path(result_path, "summary")
        write_utf8(summary_path, json.dumps(inspect_summary(document), ensure_ascii=False, separators=(",", ":")))
    if getattr(arguments, "event", None):
        signature_path = _output_path(result_path, "signature")
        write_utf8(signature_path, json.dumps(event_signature(document, arguments.event), ensure_ascii=False, separators=(",", ":")))
    return {"result_path": result_path, "log_path": log_path, "summary_path": summary_path, "signature_path": signature_path, "document": document}


def main(argv: list[str] | None = None) -> int:
    try:
        result = run(_parser().parse_args(argv))
        write_output_paths(result["result_path"], result["log_path"])
        if result["summary_path"] is not None:
            print(f"SUMMARY={result['summary_path']}")
        if result["signature_path"] is not None:
            print(f"SIGNATURE={result['signature_path']}")
        return 0
    except BlueprintError as exc:
        print(str(exc), file=sys.stderr)
        return 64
    except Exception as exc:  # Keep the wrapper's historical failure contract.
        print(str(exc), file=sys.stderr)
        return 64


if __name__ == "__main__":
    raise SystemExit(main())
