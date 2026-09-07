"""Unified command router for blueprint tooling."""

from __future__ import annotations

import sys
from pathlib import Path

from blueprint_support import BlueprintError


_OPERATIONS = {"inspect", "find", "refs", "diff", "setup"}
_HELP_FLAGS = {"-h", "--help"}
_PROJECT_FLAGS = {"-project", "--project"}
_ENGINE_ROOT_FLAGS = {"-engineroot", "--engine-root"}
_LOG_FLAGS = {"-log", "--log"}
_NO_PROJECT_MUTATION_FLAGS = {"-noprojectmutation", "--no-project-mutation"}


def _print_help() -> None:
    print(
        """用法:
          python blueprint.py [-Project <project.uproject>] [-EngineRoot <path>] [-Log] <operation> [arguments]

操作:
          inspect     读取蓝图、枚举或结构体的 canonical JSON
          find        按名称搜索可读取的资产
          refs        查询资产依赖或反向引用
          setup       定位引擎并安装/验证全局 N2CAssetExportLite 插件
          diff        对比两个 Git revision 中的同一资产

全局参数:
          -Project, --project <project.uproject>
                    显式指定项目；省略时从当前目录定位唯一的 *.uproject
          -EngineRoot, --engine-root <path>
                    显式指定 Unreal Engine 根目录，覆盖项目 EngineAssociation
          -Log, --log
                    创建并输出日志；默认不创建日志文件，也不输出 LOG=
          -NoProjectMutation, --no-project-mutation
                    禁止 setup 自动修改项目 .uproject；缺少插件声明时直接失败

示例:
          python blueprint.py -Project WiiSport.uproject inspect /Game/UI/BP_Menu
          python blueprint.py inspect /Game/UI/BP_Menu
          python blueprint.py -Log inspect /Game/UI/BP_Menu

使用以下命令查看参数:
          python blueprint.py inspect --help
          python blueprint.py find --help
          python blueprint.py refs --help
          python blueprint.py diff --help
"""
    )


def _discover_project() -> str:
    """Find the single project file in the current project directory."""
    working_directory = Path.cwd()
    candidates = sorted(working_directory.glob("*.uproject"))
    if len(candidates) == 1:
        return str(candidates[0])
    if not candidates:
        raise BlueprintError(
            f"no .uproject found in {working_directory}; pass -Project <project.uproject> explicitly"
        )
    names = ", ".join(path.name for path in candidates)
    raise BlueprintError(
        f"multiple .uproject files found in {working_directory}: {names}; "
        "pass -Project <project.uproject> explicitly"
    )


def _extract_global_options(arguments: list[str]) -> tuple[str | None, str | None, bool, bool, list[str]]:
    project: str | None = None
    engine_root: str | None = None
    log = False
    no_project_mutation = False
    command_line: list[str] = []
    index = 0
    while index < len(arguments):
        argument = arguments[index]
        if argument.lower() in _LOG_FLAGS:
            if log:
                raise BlueprintError("-Log may only be specified once")
            log = True
            index += 1
            continue
        if argument.lower() in _ENGINE_ROOT_FLAGS:
            if engine_root is not None:
                raise BlueprintError("-EngineRoot may only be specified once")
            if index + 1 >= len(arguments) or arguments[index + 1].startswith("-"):
                raise BlueprintError("-EngineRoot requires a <engine-root> value")
            engine_root = arguments[index + 1]
            index += 2
            continue
        if argument.lower() in _NO_PROJECT_MUTATION_FLAGS:
            if no_project_mutation:
                raise BlueprintError("-NoProjectMutation may only be specified once")
            no_project_mutation = True
            index += 1
            continue
        if argument.lower() not in _PROJECT_FLAGS:
            command_line.append(argument)
            index += 1
            continue
        if project is not None:
            raise BlueprintError("-Project may only be specified once")
        if index + 1 >= len(arguments) or arguments[index + 1].startswith("-") or arguments[index + 1].lower() in _OPERATIONS:
            raise BlueprintError("-Project requires a <project.uproject> value")
        project = arguments[index + 1]
        index += 2
    return project, engine_root, log, no_project_mutation, command_line


def _print_operation_help(operation: str) -> None:
    usage = f"python blueprint.py [-Project <project.uproject>] [-Log] {operation}"
    if operation == "inspect":
        print(f"用法:\n  {usage} <target> [-Graph <exact-graph>] [-Event <event>] [-Summary] [-EditorCmdPath <path>] [-TimeoutSeconds <seconds>]")
    elif operation == "find":
        print(f"用法:\n  {usage} <target> [-Kind <kind>] [-Limit <count>] [-EditorCmdPath <path>] [-TimeoutSeconds <seconds>]")
    elif operation == "refs":
        print(f"用法:\n  {usage} <target> [-Kind <kind>] [-Reverse] [-Limit <count>] [-EditorCmdPath <path>] [-TimeoutSeconds <seconds>]")
    elif operation == "setup":
        print(f"用法:\n  {usage} [-EngineRoot <path>] [-Force] [-Verify] [-VerifyOnly] [-NoProjectMutation]")
    else:
        print(f"用法:\n  {usage} <base> <head> <target> [-EditorCmdPath <path>] [-TimeoutSeconds <seconds>]")
    print("\n全局参数可放在操作前后。省略 -Project 时从当前目录查找唯一的 *.uproject；默认仅输出 RESULT=，指定 -Log 才输出 LOG=。")


def _operation_from(command_line: list[str]) -> str:
    if not command_line:
        raise BlueprintError("an operation is required; run blueprint.py --help")
    operation = command_line[0].lower()
    if operation in _OPERATIONS:
        return operation
    candidate = Path(command_line[0])
    if command_line[0].lower().endswith(".uproject") or candidate.exists():
        raise BlueprintError("project paths must be specified with -Project <project.uproject>")
    raise BlueprintError(f"unknown operation: {command_line[0]}; run blueprint.py --help")


def _operation_main(operation: str):
    if operation == "diff":
        from blueprint_history_diff import main as operation_main
    else:
        from blueprint_inspect import main as operation_main
    return operation_main


def _engine_root_from_command_line(command_line: list[str]) -> str | None:
    """Derive the engine root from an operation-level EditorCmdPath override."""
    for index, argument in enumerate(command_line[:-1]):
        if argument.lower() not in {"-editorcmdpath", "--editor-cmd-path"}:
            continue
        editor_path = Path(command_line[index + 1])
        if editor_path.name.lower() not in {"ue4editor-cmd.exe", "unrealeditor-cmd.exe"}:
            return None
        return str(editor_path.parent.parent.parent.parent)
    return None


def _dispatch(project: str, engine_root: str | None, operation: str, command_line: list[str], log: bool, no_project_mutation: bool) -> int:
    if operation == "setup":
        from blueprint_setup import main as setup_main
        setup_arguments = ["-Project", project]
        if engine_root:
            setup_arguments.extend(["-EngineRoot", engine_root])
        setup_arguments.extend(command_line[1:])
        if no_project_mutation:
            setup_arguments.append("-NoProjectMutation")
        return setup_main(setup_arguments)
    from blueprint_setup import ensure_plugin
    setup_engine_root = engine_root or _engine_root_from_command_line(command_line)
    ensure_plugin(
        project or _discover_project(),
        engine_root_value=setup_engine_root,
        allow_project_mutation=not no_project_mutation,
    )
    operation_main = _operation_main(operation)
    operation_arguments = command_line[1:]
    if log:
        operation_arguments.append("-Log")
    if operation == "diff":
        return operation_main([project, *operation_arguments])
    return operation_main([project, operation, *operation_arguments])


def main(argv: list[str] | None = None) -> int:
    arguments = list(sys.argv[1:] if argv is None else argv)
    if not arguments or arguments[0] in _HELP_FLAGS:
        _print_help()
        return 0
    project, engine_root, log, no_project_mutation, command_line = _extract_global_options(arguments)
    if not command_line or command_line[0] in _HELP_FLAGS:
        _print_help()
        return 0
    operation = _operation_from(command_line)
    if len(command_line) == 2 and command_line[1] in _HELP_FLAGS:
        _print_operation_help(operation)
        return 0
    return _dispatch(project or _discover_project(), engine_root, operation, command_line, log, no_project_mutation)


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except BlueprintError as exc:
        print(str(exc), file=sys.stderr)
        raise SystemExit(64)
