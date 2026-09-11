---
name: blueprint
description: 读取和比较 Unreal Engine 4.27 项目中的蓝图、枚举、结构体及资产引用。
---

# Blueprint 资产读取技能

通过 `scripts\blueprint.py` 读取 Unreal Engine 4.27 资产。该入口只读资产，不编辑或保存资产。

## 入口与前置 setup

请从本技能目录（包含 `scripts` 子目录）执行以下命令。

```powershell
$SkillDir = (Get-Location).Path
$Blueprint = Join-Path $SkillDir "scripts\blueprint.py"
$BlueprintDoctor = Join-Path $SkillDir "scripts\blueprint_doctor.py"
```

如果当前目录不是本技能目录，也可以先显式设置 `$SkillDir` 为本文件所在目录：

```powershell
$SkillDir = "D:\path\to\blueprint"
$Blueprint = Join-Path $SkillDir "scripts\blueprint.py"
$BlueprintDoctor = Join-Path $SkillDir "scripts\blueprint_doctor.py"
```

执行 `inspect`、`find`、`refs` 或 `diff` 前，入口会自动执行一次幂等 setup：

1. 在当前目录定位唯一的 `.uproject`，或使用 `-Project` 显式指定。
2. 读取项目的 `EngineAssociation`。
3. 在 Unreal 注册表中解析 UE4.27 引擎目录。
4. 检查全局 `N2CAssetExportLite` 插件的源码版本、hash 和 Win64 DLL。
5. 插件缺失或过期时，使用该引擎的 `RunUAT.bat BuildPlugin` 编译并安装到 `Engine\Plugins\Marketplace`。
6. 首次安装或插件版本变化后，启动一次 `N2CBlueprint` smoke test。
7. setup 失败时停止，不继续读取资产。

安装过程可能需要管理员权限，因为 Epic Launcher 默认将引擎放在 `Program Files` 下。执行前请关闭正在运行的 Unreal Editor。

手动 setup：

```powershell
python $Blueprint -Project D:\path\Game.uproject setup
```

显式指定引擎或强制重装：

```powershell
python $Blueprint -Project D:\path\Game.uproject setup `
  -EngineRoot D:\UE_Witi -Force -Verify
```

完整诊断：

```powershell
python $BlueprintDoctor -Project D:\path\Game.uproject
```

## 操作

- `inspect`：读取指定蓝图、枚举或结构体；可输出紧凑摘要或事件签名。
- `find`：按名称搜索可读取的资产。
- `refs`：查询资产的依赖或反向引用。
- `diff`：读取两个 Git revision 中的同一资产并比较变化。
- `setup`：定位引擎并安装或验证全局 `N2CAssetExportLite` 插件。

## 常用命令与帮助

```powershell
# 读取资产
python $Blueprint inspect /Game/Path/BP_Name

# 读取大蓝图的紧凑摘要（图表清单与计数）
python $Blueprint inspect /Game/Path/BP_Name -Summary

# 读取自定义事件的调用参数签名（含位置、方向和容器类型）
python $Blueprint inspect /Game/Path/BP_Name -Event OnMsgDeleteGuest

# 仅读取名称完全匹配的图表；先使用 -Summary 确认可用名称
python $Blueprint inspect /Game/Path/BP_Name -Graph EventGraph_Account

# 搜索资产
python $Blueprint find Player -Kind Blueprint -Limit 20

# 查询依赖或反向引用
python $Blueprint refs /Game/Path/BP_Name -Reverse -Kind Hard -Limit 100

# 比较两个 Git revision 中的同一资产
python $Blueprint diff HEAD~1 HEAD /Game/Path/BP_Name

# 对历史比较保留完整编辑器诊断到日志文件
python $Blueprint -Log diff HEAD~1 HEAD /Game/Path/BP_Name

# 手动执行 setup
python $Blueprint -Project D:\path\Game.uproject setup

# 查看入口或具体操作的帮助
python $Blueprint --help
python $Blueprint <operation> --help
```

需要处理当前目录以外的项目时，给操作添加 `-Project D:\path\Game.uproject`。

## 运行约束与输出

结果、临时分析空间和可选日志写入项目的 `Saved\N2C` 目录。

`diff` 使用 Git worktree、Git LFS 和临时 overlay，不切换或改写当前工作区。

资产读取成功时，入口默认输出 `RESULT=<结果文件>`；读取该文件获取 canonical JSON。对大型蓝图，优先使用 `-Summary`，它额外输出 `SUMMARY=<摘要文件>`，避免读取完整单行 JSON。使用 `-Event <名称>` 时额外输出 `SIGNATURE=<签名文件>`；签名中的 `position` 是传入 UnLua/UFunction 的参数位置，`type` 包含类别、容器和类型路径。

`-Graph` 按图表名称精确匹配（不按种类匹配）；无匹配会失败并列出可用名称。先用 `-Summary` 取得候选名称。

`diff` 要求 base 与 head 解析为不同的 commit；相同 revision 会在创建 Git worktree 或启动 Unreal 前失败。`diff` 失败时总会把完整诊断写入 `Saved\Logs\N2C` 并输出日志路径；常规历史比较仍建议显式使用 `-Log` 以保留成功操作的时序信息。

setup 成功时输出项目、引擎、编辑器、插件、版本、hash、变更状态和 `SMOKE_TEST=` 等键值。`SMOKE_TEST` 可能为 `skipped` 或 `passed`。

## 参数

通用参数：

- `-Project`：显式指定项目路径；省略时从当前目录定位唯一 `.uproject`。
- `-NoProjectMutation`：禁止自动 setup 修改 `.uproject`；项目未声明 `N2CAssetExportLite` 时直接失败。

setup 参数：

- `-EngineRoot`：引擎自动定位失败时，显式指定引擎目录。
- `-Force`：强制重新编译并安装插件。
- `-Verify`：在常规 setup 后验证插件并运行 smoke test；插件缺失或过期时仍会安装或更新插件，但不会修改 `.uproject`。
- `-VerifyOnly`：只验证已有的引擎和插件并运行 smoke test；不会安装、替换或编译插件，也不会修改 `.uproject`。项目必须已有 `N2CAssetExportLite` 声明。

资产读取参数：

- `-Log`：生成并输出本次读取操作的日志文件。
- `-EditorCmdPath`：编辑器自动定位失败时，显式指定 `UE4Editor-Cmd.exe`。
- `-TimeoutSeconds`：单次读取超时时间，默认 `300` 秒。
- `-Graph`：仅用于 `inspect`，指定蓝图图表。
- `-Event`：仅用于 `inspect`，按自定义事件名称输出稳定的参数签名；名称未找到时失败。
- `-Summary`：仅用于 `inspect`，输出适合大资产消费的摘要文件。
- `-Kind`：用于 `find` 或 `refs`。
- `-Reverse`：仅用于 `refs`，查询反向引用。
- `-Limit`：用于 `find` 和 `refs`，范围为 `1` 到 `10000`。
