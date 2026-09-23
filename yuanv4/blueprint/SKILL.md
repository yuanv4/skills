---
name: blueprint
description: Read and compare Blueprints, user-defined enums, structs, and asset references in Unreal Engine 4.27 projects on Windows. Use to inspect Blueprint logic or graphs, extract custom-event parameter signatures for UnLua/UFunction calls, search assets, query dependencies and referencers, compare assets across Git revisions, or diagnose the N2CAssetExportLite plugin. Not for editing or saving assets.
---

# Blueprint 资产读取

使用 [scripts/blueprint.py](scripts/blueprint.py) 作为统一入口。先确认项目和环境，再选择最小输出范围。

## 安全边界与前提

- 在 Windows / UE4.27 环境执行。确认 Python 可用，并显式指定 `.uproject`；省略 `-Project` 时，只从**当前工作目录**查找唯一项目，不从技能目录推断项目。
- 区分“资产只读”和“环境不变”：`inspect`、`find`、`refs`、`diff` 均先自动 setup，可能为 `.uproject` 添加插件声明、编译并安装引擎级插件。首次运行或环境变化前，先阅读 [setup 与诊断](references/setup.md)，说明写入范围并取得许可。
- 不把 `-NoProjectMutation` 当作完全只读模式：它只禁止修改 `.uproject`，不禁止安装插件。`setup -VerifyOnly` 不安装插件、不改项目，但仍启动 smoke test 并产生运行产物；它也不会关闭后续读取命令的自动 setup。
- 关闭正在运行的 Unreal Editor 后再安装插件。权限不足或 setup 失败时停止，不绕过权限、不继续读取。
- 不移动 `plugin-source/`：setup 按此固定相对路径读取随附的 `N2CAssetExportLite` 源码。

## 最短流程

将 `$SkillDir` 替换为本 `SKILL.md` 所在目录的绝对路径；不要求切换工作目录：

```powershell
$SkillDir = "D:\path\to\blueprint"
$Blueprint = Join-Path $SkillDir "scripts\blueprint.py"
$Project = "D:\path\Game.uproject"

# 不启动 Unreal 的参数帮助
python $Blueprint --help
# 完成前置检查并获准自动 setup 后，优先读取摘要
python $Blueprint -Project $Project inspect /Game/Path/BP_Name -Summary
```

1. 不知道资产路径时，使用 `find`，限定种类和结果数。
2. 查看大蓝图时先用 `inspect -Summary`，再按需读取图表或事件，不直接加载完整单行 JSON。
3. 查询依赖时使用 `refs`；查询被谁引用时加 `-Reverse`。
4. 比较历史时使用 `diff <base> <head> <asset>`，确保 revision 解析为不同 commit；先确认 Git LFS 可用及所需历史资产可获取。
5. 读取命令返回的结果文件；失败时保留错误和日志路径，不把未生成的结果当成空资产。

## 按需参考

| 任务 | 读取 |
|---|---|
| 首次运行、引擎定位、插件安装/验证、权限或 setup 故障 | [setup 与诊断](references/setup.md) |
| inspect/find/refs/diff 命令、参数和输出语义 | [命令与输出](references/commands.md) |

## 结果与交付

- 从 `RESULT=` 指向的文件读取 canonical JSON；`-Summary` 额外返回 `SUMMARY=`，`-Event` 额外返回 `SIGNATURE=`。
- 按图表**名称精确匹配** `-Graph`，不要使用图表种类代替名称；从摘要获取候选名称。
- 解释事件签名时，保留 `position`（UnLua/UFunction 参数位置）和 `type`（类别、容器、类型路径）。
- 区分 setup 写入与历史比较：`diff` 阶段使用 Git worktree、Git LFS 和临时 overlay，不切换当前工作区；前置 setup 仍可能修改项目声明。
- 报告项目、资产、操作/筛选条件、比较的 revision、结果路径和结论。结果与临时分析空间位于 `Saved\N2C`；历史比较失败的完整诊断位于 `Saved\Logs\N2C`。不把输出文件生成成功等同于完整业务逻辑已验证。
