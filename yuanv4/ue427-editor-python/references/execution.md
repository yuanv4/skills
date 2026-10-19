# Python commandlet 执行

先发现目标引擎与绝对项目路径、检查运行中的 Editor，并读取项目指令。PythonScriptPlugin 提供 Python，EditorScriptingUtilities 提供本探针所需的 EditorAssetLibrary；在临时宿主可显式启用二者，在目标项目中遵循已有配置授权。必须实际运行探针，不能只检查 `.uproject` 列表。

在 PowerShell 中设置 `$EditorCmd` 为发现的 `UE4Editor-Cmd.exe` 绝对路径，`$Project` 为明确 `.uproject` 绝对路径，`$Script` 为本技能 `examples/capability_probe.py` 或任务脚本绝对路径；三者均须存在。`$ReportDir` 为本次运行的绝对输出目录：

```powershell
$runId = [guid]::NewGuid().ToString('N')
$report = Join-Path $ReportDir "$runId.json"
$log = Join-Path $ReportDir "$runId.log"
New-Item -ItemType Directory -Force $ReportDir | Out-Null
if (Test-Path $report) { throw '拒绝旧报告' }
$env:UE427_TASK_REPORT = $report
try {
    & $EditorCmd $Project '-run=pythonscript' "-script=$Script" `
        '-unattended' '-nop4' '-nosplash' "-abslog=$log"
    $exitCode = $LASTEXITCODE
    if (!(Test-Path $report)) { throw "没有完成报告；exit=$exitCode；log=$log" }
    $r = Get-Content -Raw $report | ConvertFrom-Json
    if ($exitCode -ne 0 -or $r.status -ne 'ok' -or
        $r.errors -isnot [array] -or $r.errors.Count -ne 0) {
        throw "任务失败或状态不明确；report=$report；log=$log；exit=$exitCode"
    }
    $r
} finally {
    Remove-Item Env:UE427_TASK_REPORT -ErrorAction SilentlyContinue
}
```

这就是原生路径：`UE4Editor-Cmd.exe <explicit absolute project> -run=pythonscript -script=<abs .py> -unattended -nop4 -nosplash`。无需 N2C 或 Pi 扩展。仅当操作适合无渲染环境时额外传 `-NullRHI`；它不适用于渲染/视觉验收。

探针只查询版本、包装器和 Registry/AssetTools 实例，不修改资产；报告中 `available` 每项必须可用。任务可用环境变量 `UE427_PROBE_REQUIRED` 增加逗号分隔的 `unreal` 相对符号名，完成后清除；实例属性/写权限仍须任务专门验证。可用一个故意不存在的符号验证错误报告通道，这只是故障注入，不是实际插件缺失证据。

修改脚本应复用探针的报告模式（不需要共享 runner）：先预检全部依赖，记录 `modified`、`saved` 的实际结果，在异常中记录类型、信息与 traceback；使用 `open(report, "x")` 写新 JSON，失败重新抛出。`verification` 明确当前内存还是新进程磁盘加载。即使进程退出 0，也必须拒绝错误/缺失/旧报告。不要用 finally 无条件写 `ok`。

新进程验证需再次运行只读任务，使用新的 report/log 路径，加载保存后的对象并断言实际任务结果。普通日志、缓存、Saved 文件仍可能产生；记录这些副作用，不能把“只读资产”解释成“零文件写入”。
