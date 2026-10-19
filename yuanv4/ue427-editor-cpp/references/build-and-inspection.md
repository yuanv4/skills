# 临时宿主构建与运行

## 受限构建

使用现有 Windows UE4.27 引擎与预装 C++ 工具链；不要下载/安装。先查 GUI Editor 进程及命令行，不能与同项目的未保存状态并发写入。以下只针对全新 OS 临时宿主；设置 `$EngineRoot` 为发现的引擎根目录（其下有 `Engine`），`$SkillDir` 为本技能绝对目录，均不是生产项目路径。

```powershell
$hostRoot = Join-Path ([IO.Path]::GetTempPath()) ('ue427-smoke-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path "$hostRoot/Plugins" -Force | Out-Null
$project = Join-Path $hostRoot 'SkillHost.uproject'
@{FileVersion=3; EngineAssociation=$EngineRoot; Plugins=@(
    @{Name='BlueprintInspect'; Enabled=$true}
)} | ConvertTo-Json -Depth 5 | Set-Content -Encoding utf8 $project
Copy-Item -Recurse "$SkillDir/templates/BlueprintInspect" "$hostRoot/Plugins/BlueprintInspect"
'UE427_SKILL_SMOKE_DISPOSABLE' | Set-Content -Encoding ascii "$hostRoot/SkillSmokeHost.txt"
$ubt = Join-Path $EngineRoot 'Engine/Binaries/DotNET/UnrealBuildTool.exe'
$editor = Join-Path $EngineRoot 'Engine/Binaries/Win64/UE4Editor-Cmd.exe'
& $ubt UE4Editor Win64 Development "-Project=$project" '-Module=BlueprintInspect' `
    '-NoEngineChanges' '-NoHotReload' '-NoHotReloadFromIDE' "-Log=$hostRoot/build.log"
if ($LASTEXITCODE -ne 0) { throw "停止，检查 $hostRoot/build.log；不要放宽引擎保护" }
```

UE4.27 目标叫 `UE4Editor`，不是 UE5 的 `UnrealEditor`。此命令仅编译插件；观察实际动作，若 UBT 要求引擎变更/重建或缺依赖就停止。普通规则/缓存可能被读取或更新；这些开关不意味着工具完全不写任何缓存。不要主动写引擎目录。

此环境的模块限定构建生成了 DLL，但没有生成插件 `UE4Editor.modules`，首次启动因此无法发现模块。仅在 **刚用同一引擎成功编译此插件** 且临时插件缺少清单时，可在插件目录写最小发现清单，读取引擎 BuildId，绝不改引擎清单；不要用它掩盖跨引擎/过期二进制不兼容：

```powershell
$bin = "$hostRoot/Plugins/BlueprintInspect/Binaries/Win64"
if (!(Test-Path "$bin/UE4Editor-BlueprintInspect.dll")) { throw '插件未编译' }
if (!(Test-Path "$bin/UE4Editor.modules")) {
    $engineModules = Get-Content "$EngineRoot/Engine/Binaries/Win64/UE4Editor.modules" -Raw | ConvertFrom-Json
    if (!$engineModules.BuildId) { throw '缺少本地引擎 BuildId' }
    @{BuildId=$engineModules.BuildId; Modules=@{BlueprintInspect='UE4Editor-BlueprintInspect.dll'}} |
        ConvertTo-Json | Set-Content -Encoding utf8 "$bin/UE4Editor.modules"
}
```

## 固定可丢弃夹具

先 create，待进程完全退出后另起 verify。输出必须是宿主 `Saved/SkillSmokeReports` 的新绝对 JSON 路径；固定资产已存在则 create 报错，不覆盖。不要通过删除资产绕过生产项目保护。夹具创建的两个包均固定在 `/Game/SkillSmoke`；它没有通用资产路径输入。

```powershell
$reports = "$hostRoot/Saved/SkillSmokeReports"
New-Item -ItemType Directory -Force $reports | Out-Null
foreach ($mode in @('create', 'verify')) {
    $runId = [guid]::NewGuid().ToString('N')
    $output = "$reports/$mode-$runId.json"
    & $editor $project '-run=BlueprintInspect' "-Mode=$mode" '-DisposableHost' `
        "-Output=$output" '-unattended' '-nop4' '-nosplash' '-NullRHI' "-abslog=$hostRoot/$mode-$runId.log"
    $exitCode = $LASTEXITCODE
    if (!(Test-Path $output)) { throw "没有 $mode 完成报告；exit=$exitCode" }
    $r = Get-Content $output -Raw | ConvertFrom-Json
    if ($exitCode -ne 0 -or $r.status -ne 'ok' -or
        $r.errors -isnot [array] -or $r.errors.Count -ne 0) { throw "失败，检查 $output" }
    $r
}
```

## 单个已保存 Blueprint 只读运行

同一插件内独立 `UBlueprintReadOnlyCommandlet`，没有可丢弃宿主标记要求；资产读取与上面的写入夹具分开。先用临时宿主编译/验证；在其他项目运行仍先读取该项目说明、确认项目级插件与既有授权，不能自动安装到生产项目。可以在上述 create/verify 后读取已保存夹具，也可以读取独立宿主中现有的明确磁盘对象。

```powershell
$asset = '/Game/SkillSmoke/BP_SkillSmoke.BP_SkillSmoke'
$reportDir = Join-Path $hostRoot 'Saved/BlueprintInspectReports'
New-Item -ItemType Directory -Force $reportDir | Out-Null
$runId = [guid]::NewGuid().ToString('N')
$output = Join-Path $reportDir "inspect-$runId.json"
$log = Join-Path $hostRoot "inspect-$runId.log"
$assetFiles = @(
    (Join-Path $hostRoot 'Content/SkillSmoke/BP_SkillSmoke.uasset'),
    (Join-Path $hostRoot 'Content/SkillSmoke/WBP_SkillSmoke.uasset')
) # 明确列出本次加载的目标磁盘资产；有 .uexp/.ubulk 等 sidecar 时一并加入
$before = @{}; foreach ($file in $assetFiles) { $before[$file] = (Get-FileHash $file -Algorithm SHA256).Hash }
& $editor $project '-run=BlueprintReadOnly' "-Asset=$asset" "-Output=$output" '-Summary' `
    '-unattended' '-nop4' '-nosplash' '-NullRHI' "-abslog=$log"
$exitCode = $LASTEXITCODE
if (!(Test-Path $output)) { throw "没有新报告，exit=$exitCode；检查 $log" }
$r = Get-Content $output -Raw | ConvertFrom-Json
$logText = Get-Content $log -Raw
if ($exitCode -ne 0 -or $r.status -ne 'ok' -or
    $r.errors -isnot [array] -or $r.errors.Count -ne 0 -or !$r.requested_scope_complete -or
    $logText -notmatch 'LogExit: Editor shut down' -or $logText -notmatch 'LogExit: Exiting\.') {
    throw "读取或正常退出未通过；report=$output；log=$log；exit=$exitCode"
}
foreach ($file in $assetFiles) {
    if ((Get-FileHash $file -Algorithm SHA256).Hash -ne $before[$file]) { throw "目标资产字节改变：$file" }
}
$r.graphs | Select-Object path, node_count
```

取得图路径后，**新报告/新日志/新进程**省略 `-Summary`，可添加 `"-Graph=/Game/SkillSmoke/BP_SkillSmoke.BP_SkillSmoke:SkillEventGraph"`；省略两者输出全部本资产图细节。Widget 路径为 `/Game/SkillSmoke/WBP_SkillSmoke.WBP_SkillSmoke`，另起进程读取。详情、ID/连线解析、签名区别和硬限制见[图与 UMG](blueprint-umg.md)。`-MaxNodes=1` / `-MaxPins=1` 可用此夹具验证超限失败。

只读输出必须是**直接**位于 `<project>/Saved/BlueprintInspectReports` 的新绝对 drive path `.json`；文件名 stem 限1–96个 ASCII 字母/数字/`_`/`-`，拒绝 CON/PRN/AUX/NUL/COM1–9/LPT1–9 等设备名；拒绝其他目录、UNC/设备/流路径、相对路径和已有输出。Windows `CreateFileW(CREATE_NEW)` 在打开时也拒绝已有文件（UE4.27 `FILEWRITE_NoReplaceExisting` 仅在 OpenWrite(CREATE_ALWAYS) 前检查，存在竞态，故不用于这里）。无效/已有输出返回2且不写新报告，应检查错误日志和已有文件哈希；安全输出下的输入/资产/选图/限制错误返回1，报告 `status=error`、`errors` 非空、`requested_scope_complete=false`。JSON序列化/16 MiB报告上限/写入错误返回3，报告可能缺失或不完整，消费者必须拒绝。成功才返回0；UE框架本身的加载错误或关闭崩溃仍可能改变最终退出码，因此同时保留日志和进程结果。

入口不 SavePackage/CompileBlueprint/修改资产，禁用目标的 compile-on-load，但 UE4.27 的 `LOAD_DisableCompileOnLoad` **不递归**，依赖仍可能编译；PostLoad/兼容修复、日志、缓存、Saved 写入不能排除。`modified/saved=[]` 不等于零写入。SHA256只支持本次列出的目标文件字节未变，不证明所有引擎/依赖/缓存零变化。可按环境将 `UE-LocalDataCachePath` 指向临时 DDC、`UE-SharedDataCachePath=None` 并加 `-ddc=NoShared`；仍不把它当所有写入的隔离沙箱。

保留宿主、日志及报告供审查后再清理。生产需求需要读取项目指令并缩小修改范围，采用现有授权和常规编译/重开流程；本例的宿主标记是防误运行条件，不是授权流程。这里的 NullRHI 仅证明结构、编译、保存/重载 API 可用，不证明运行时或画面。
