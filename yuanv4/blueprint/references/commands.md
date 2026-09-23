# 命令与输出

先按 [SKILL.md](../SKILL.md) 确认自动 setup 的写入许可，定义 `$Blueprint` 和 `$Project`。所有读取命令都执行前置 setup；下列示例不是需要全部运行的清单。

## 选择操作

```powershell
# 读取蓝图、用户枚举或结构体
python $Blueprint -Project $Project inspect /Game/Path/BP_Name

# 大蓝图先读摘要：图表清单与计数
python $Blueprint -Project $Project inspect /Game/Path/BP_Name -Summary

# 自定义事件的参数签名：含位置、方向和容器类型
python $Blueprint -Project $Project inspect /Game/Path/BP_Name -Event OnMsgDeleteGuest

# 先用摘要确认名称，再精确筛选图表
python $Blueprint -Project $Project inspect /Game/Path/BP_Name -Graph EventGraph_Account

# 按名称搜索资产
python $Blueprint -Project $Project find Player -Kind Blueprint -Limit 20

# 查询反向硬引用；不加 -Reverse 时查询依赖
python $Blueprint -Project $Project refs /Game/Path/BP_Name -Reverse -Kind Hard -Limit 100

# 比较同一资产的两个历史版本，并保留成功/失败的诊断
python $Blueprint -Project $Project -Log diff HEAD~1 HEAD /Game/Path/BP_Name

# 查看特定操作帮助，不执行 setup
python $Blueprint inspect --help
python $Blueprint find --help
python $Blueprint refs --help
python $Blueprint diff --help
python $Blueprint setup --help
```

## 参数

| 参数 | 适用范围与语义 |
|---|---|
| `-Project` | 显式指定 `.uproject`；省略时从当前工作目录定位唯一项目 |
| `-EngineRoot` | 显式指定引擎根目录，覆盖自动定位 |
| `-NoProjectMutation` | 禁止自动 setup 修改 `.uproject`；不禁止安装插件 |
| `-Log` | 读取或比较时生成日志并输出路径 |
| `-EditorCmdPath` | 读取或比较时显式指定 `UE4Editor-Cmd.exe` |
| `-TimeoutSeconds` | 单次读取超时，默认 300 秒 |
| `-Graph` | 仅 `inspect`；按图表名称精确匹配，不按种类匹配 |
| `-Event` | 仅 `inspect`；按自定义事件名称输出参数签名 |
| `-Summary` | 仅 `inspect`；输出摘要文件 |
| `-Kind` | `find` 或 `refs` 的种类筛选 |
| `-Reverse` | 仅 `refs`；查询反向引用 |
| `-Limit` | `find` 或 `refs`；范围 1–10000 |

通用参数可放在操作前后。`-Force`、`-Verify` 和 `-VerifyOnly` 的安装语义见 [setup 与诊断](setup.md)。

## 输出与失败处理

- 资产读取成功时，从 `RESULT=<结果文件>` 读取 canonical JSON。
- `-Summary` 额外输出 `SUMMARY=<摘要文件>`；优先消费摘要，避免读取大资产的完整单行 JSON。
- `-Event` 额外输出 `SIGNATURE=<签名文件>`。保留 `position`（传入 UnLua/UFunction 的参数位置）、方向及 `type`（类别、容器、类型路径）；不要按显示顺序重新推断位置。
- `-Graph` 无匹配时失败并列出可用名称；先用 `-Summary` 获取候选名称。`-Event` 未找到指定事件时也会失败。
- 结果、临时分析空间及常规读取的可选日志写入项目 `Saved\N2C`。
- `diff` 要求 base/head 解析为不同 commit；同一 commit 会在历史比较创建 worktree 或启动其编辑器前失败，但统一入口的自动 setup 已先执行。
- `diff` 使用 Git worktree、Git LFS 和临时 overlay，不切换当前工作区。不要手工 checkout 覆盖当前项目来代替历史比较。
- `diff` 失败时总会把完整诊断写入 `Saved\Logs\N2C` 并输出日志路径；常规历史比较也建议加 `-Log`，保留成功操作的时序信息。
