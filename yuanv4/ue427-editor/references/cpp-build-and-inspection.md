# 临时构建、明确项目执行

## 窄脚本与证据合同

使用已安装的 **PowerShell 7**、匹配 UE4.27 和 C++ 工具链；缺少则报告，不安装。路径基于当次发现的技能目录解析。读取目标项目/祖先 AGENTS，沿用已有授权；不杀用户进程。两个入口共用 [common.ps1](../scripts/common.ps1)，没有 Pi 扩展、后台任务服务或在线 DLL。

- [build-module.ps1](../scripts/build-module.ps1)：显式 Engine/Project/Plugin/Module/EvidenceRoot，可指定项目 Editor Target（默认 UE4Editor）。只运行正常 UBT/UHT，始终携带 `-NoEngineChanges -NoHotReload -NoHotReloadFromIDE`。插件必须是该构建宿主发现的同一插件，勿把另一个同名模块的 DLL 当结果。
- [run-commandlet.ps1](../scripts/run-commandlet.ps1)：显式 Engine/Project/Commandlet/TaskKind/ExpectedSchema/EvidenceRoot；原生入口还需 Plugin/BuildManifest。只支持 BlueprintReadOnly、固定可丢弃 BlueprintInspect、pythonscript。不接受任意额外启动参数；Python 用 Script/TaskEnvironment。`ReadOnly` 是调用者已审查代码的意图声明，**不是任意 Python 的只读沙箱**。写任务必须明确 WriteScope 包集合；报告越界即失败，这不能撤回脚本已经产生的副作用。
- 每次自动创建新的 `run-<guid>` 证据目录、新 report/log；不提供覆盖旧报告选项。`invocation.json` 在启动前写入，`process-start.json` 在启动后立即持久化 PID/父 PID/完整 argv/时间/可执行文件 SHA256。最终 `manifest.json` 记录引擎版本与 Build.version/引擎 modules 身份、插件完整 Source/descriptor、DLL/发现清单、输入文件前后 SHA256、脚本身份、退出码、报告 schema/status/errors/完整性、实际 modified/saved 和正常关闭结果。没有最终 manifest 的中断运行不能判成功。
- 报告须有调用者指定 schema、`status=ok`、`errors=[]`、`requested_scope_complete=true` 及数组 modified/saved。原生 reader 为 `ue427-blueprint-readonly-v2`，固定夹具为 `ue427-disposable-fixture-v2`，Python 示例为 `ue427-python-task-v1`。同时要求 exit0、`LogExit: Editor shut down` 与 `LogExit: Exiting.`，拒绝 fatal/崩溃日志。缺失/坏报告、错误报告但exit0、正常报告但非零/异常退出均失败。
- 调用前拒绝同项目/同名项目 Editor 或未知命令行 Editor，以及活动 UBT/UHT；不关闭或复用它们。检查存在启动竞态，不构成跨工具进程锁。执行为前台等待；不自动超时杀进程/重试写任务。正常退出后仅对继承 console 管道最多等待4秒并标记捕获完整性；UE绝对日志另存。遇挂起保留 process-start/log，先核对身份与部分状态，再依既有授权处理自己的进程。

## 新临时宿主与最早编译

以下变量由环境发现：`$EngineRoot` 为引擎根（其下有 Engine），`$Skill` 为本技能绝对目录。使用新 ASCII **无空格构建宿主路径**；此机器4.27 UBT在含空格+Unicode宿主路径生成的MSVC response发生拆分，失败证据保留。runner 自身按 argv 传参；Python真实进程已验证空格/Unicode项目和输入路径，但不承诺修复引擎工具链的路径缺陷。

```powershell
$evidence = Join-Path ([IO.Path]::GetTempPath()) ('ue427-' + [guid]::NewGuid().ToString('N'))
$hostRoot = Join-Path $evidence 'Host'
New-Item -ItemType Directory -Path "$hostRoot/Plugins" -Force | Out-Null
$project = Join-Path $hostRoot 'SkillHost.uproject'
@{FileVersion=3; EngineAssociation=$EngineRoot; Plugins=@(
    @{Name='BlueprintInspect'; Enabled=$true}
)} | ConvertTo-Json -Depth 5 | Set-Content -Encoding utf8 $project
Copy-Item -Recurse "$Skill/templates/BlueprintInspect" "$hostRoot/Plugins/BlueprintInspect"
'UE427_SKILL_SMOKE_DISPOSABLE' | Set-Content -Encoding ascii "$hostRoot/SkillSmokeHost.txt"
$plugin = "$hostRoot/Plugins/BlueprintInspect/BlueprintInspect.uplugin"
$build = & "$Skill/scripts/build-module.ps1" -Engine $EngineRoot -Project $project `
    -Module BlueprintInspect -Plugin $plugin -EvidenceRoot "$evidence/build"
$buildManifest = Join-Path $build 'manifest.json'
```

最小 reader 可运行后立即构建并新进程读已保存夹具，早于大段 helper/文档修改。构建失败先检查 manifest/日志与磁盘状态；不要移除保护开关或自动重跑写任务。模块限定构建可能没有生成插件 `UE4Editor.modules`：脚本仅在刚成功编译且该文件不存在时，以**同一引擎** BuildId 和刚得到的模块 DLL 创建最小插件发现清单；已有但不匹配则报错，绝不改引擎清单。清单是发现映射，不是重新编译/兼容性证明。

## 固定夹具与 reader

```powershell
$run = @{Engine=$EngineRoot; Project=$project; Plugin=$plugin; BuildManifest=$buildManifest;
    EvidenceRoot="$evidence/runs"; NullRHI=$true}
& "$Skill/scripts/run-commandlet.ps1" @run -Commandlet BlueprintInspect -TaskKind Write `
    -ExpectedSchema ue427-disposable-fixture-v2 -TaskArguments @('-Mode=create','-DisposableHost') `
    -WriteScope @('/Game/SkillSmoke/BP_SkillSmoke','/Game/SkillSmoke/WBP_SkillSmoke')
# create完全退出后，在新进程verify，不保存。
& "$Skill/scripts/run-commandlet.ps1" @run -Commandlet BlueprintInspect -TaskKind ReadOnly `
    -ExpectedSchema ue427-disposable-fixture-v2 -TaskArguments @('-Mode=verify','-DisposableHost')
& "$Skill/scripts/run-commandlet.ps1" @run -Commandlet BlueprintReadOnly -TaskKind ReadOnly `
    -ExpectedSchema ue427-blueprint-readonly-v2 `
    -TaskArguments @('-Asset=/Game/SkillSmoke/WBP_SkillSmoke.WBP_SkillSmoke') `
    -InputFiles @("$hostRoot/Content/SkillSmoke/WBP_SkillSmoke.uasset")
```

原生 reader 报告仍只允许直接位于 `<Project>/Saved/BlueprintInspectReports` 的新绝对 drive path `.json`，安全ASCII stem、1–96字符，拒绝设备名/流/UNC/相对路径/已有输出；Windows CREATE_NEW保证打开时也不覆盖。安全输出下输入错误返回1、无效或已有输出返回2、序列化/16MiB/写失败返回3。完整 pin/link/scope/limits 合同见[图与 UMG](cpp-blueprint-umg.md)。读取目标的 `.uexp/.ubulk` sidecar 也须列入 InputFiles。

## 通过 -PLUGIN 在明确项目运行

保留临时插件源/构建产物，在 runner 的 Project 改成明确目标 `.uproject`，Plugin/BuildManifest仍指向临时宿主，传目标磁盘资产和全部目标文件 InputFiles。**无需复制插件到生产 Plugins，也无需写生产 uproject。** runner 同时传 `-PLUGIN=<absolute descriptor>` 和 `-EnablePlugins=BlueprintInspect`：前者扩展发现，后者对模板 `EnabledByDefault=false` 显式启用；只传前者会出现 commandlet class not found。

运行前重新读取目标指令、核对磁盘前态/进程与授权；已有 Editor/写任务冲突时，不干扰它，用隔离宿主或捕获并校验的资产与必要依赖副本验证，并明确没有实际项目通过。要求 BuildManifest 对应同源插件、DLL/发现清单 hash未变、引擎版本/BuildId清单一致。日志需看到插件挂载、`Executing Class /Script/BlueprintInspect.BlueprintReadOnlyCommandlet` 与正常关闭；缺类检查启用参数、绝对descriptor、模块清单及DLL；缺依赖/版本不匹配停止，不安装、不伪造BuildId、不恢复退役N2C。

目标hash不变只证明所列文件字节未保存；加载时PostLoad/依赖编译、项目自带模块、普通日志/DDC/Saved副作用仍可能存在。完整过程复制到持久任务证据位置，保留失败原件、manifest及验收入口；临时目录名不是长期索引。NullRHI结构证据不能代替视觉、PIE或cook。实际记录见[验证](cpp-validation.md)。
