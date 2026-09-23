# Setup 与诊断

执行前先读 [入口安全边界](../SKILL.md)。下文复用入口中的 `$SkillDir`、`$Blueprint` 和 `$Project`。

## 自动 setup 的写入范围

`inspect`、`find`、`refs` 和 `diff` 都先执行幂等 setup：

1. 使用 `-Project`，或从当前目录定位唯一 `.uproject`。
2. 读取项目的 `EngineAssociation`，通过 Unreal 注册表解析 UE4.27 引擎；必要时用 `-EngineRoot` 显式指定。
3. 检查 `.uproject` 中的 `N2CAssetExportLite` 声明。默认可添加声明；禁止项目修改时，缺少声明就失败。
4. 检查全局插件的源码版本、hash 和 Win64 DLL；源码来自技能内固定的 `plugin-source/N2CAssetExportLite`。
5. 缺失或过期时，调用该引擎的 `RunUAT.bat BuildPlugin` 编译并安装到 `Engine\Plugins\Marketplace`。
6. 首次安装或插件变化后，启动一次 `N2CBlueprint` smoke test；失败则停止后续资产读取。

安装可能需要管理员权限，尤其引擎位于 `Program Files` 时。执行前关闭 Unreal Editor，确认允许修改项目与引擎安装目录；没有许可就停止，不以“读取资产”为由隐含批准安装。

## 选择正确模式

| 模式 | 修改 `.uproject` | 编译/安装插件 | Smoke test |
|---|---|---|---|
| 默认 setup / 读取命令的自动 setup | 允许添加声明 | 缺失或过期时执行 | 插件变化后执行 |
| `-NoProjectMutation` | 禁止；缺声明就失败 | 仍可能执行 | 插件变化后执行 |
| `setup -Verify` | 禁止；缺声明就失败 | 仍可能执行 | 执行 |
| `setup -VerifyOnly` | 禁止；缺声明就失败 | 禁止；插件/DLL 缺失就失败 | 执行 |

- `-Force` 强制重新编译并安装，不作为一般诊断参数。
- `-VerifyOnly` 不是零写入探针：仍启动编辑器 smoke test，可写日志和结果；也不保证已安装源码与随附源码一致。
- `-VerifyOnly` 仅作用于本次 setup；随后执行读取命令仍会走自动 setup。

## 常用命令

```powershell
# 按批准范围安装或更新
python $Blueprint -Project $Project setup

# 显式指定引擎；需要事先批准强制重装，项目须已有插件声明
python $Blueprint -Project $Project setup `
  -EngineRoot D:\UE_Witi -Force -Verify

# 仅验证已有安装，不修改项目或编译/安装插件
python $Blueprint -Project $Project setup -VerifyOnly

# 禁止自动添加项目插件声明，但仍允许安装/更新引擎插件
python $Blueprint -Project $Project -NoProjectMutation inspect /Game/Path/BP_Name -Summary
```

完整诊断入口：

```powershell
$BlueprintDoctor = Join-Path $SkillDir "scripts\blueprint_doctor.py"
python $BlueprintDoctor -Project $Project
```

**Doctor 默认追加 `-Verify`，仍可能安装或更新插件**。若只允许验证已有安装，显式传 `-VerifyOnly`；不要把 Doctor 当作零副作用检查。

## 判读结果

setup 成功后输出项目、引擎、编辑器、插件、版本及 hash，并用 `PROJECT_CHANGED` / `PLUGIN_CHANGED` 区分变更对象。`SMOKE_TEST=skipped` 表示本次未运行，`SMOKE_TEST=passed` 才表示本次 smoke test 通过；二者都不代表所有资产已读取成功。

失败时按阶段处理：项目定位 → 引擎定位 → 插件声明 → 编译/安装权限 → smoke test。保留实际错误；不要盲目加 `-Force`，也不要切换未知引擎规避失败。
