#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Engine,
    [Parameter(Mandatory)][string]$Project,
    [Parameter(Mandatory)][ValidateSet('BlueprintReadOnly','BlueprintInspect','pythonscript')][string]$Commandlet,
    [Parameter(Mandatory)][ValidateSet('ReadOnly','Write')][string]$TaskKind,
    [Parameter(Mandatory)][string]$ExpectedSchema,
    [Parameter(Mandatory)][string]$EvidenceRoot,
    [string]$Plugin,
    [string]$BuildManifest,
    [string]$Script,
    [string[]]$TaskArguments=@(),
    [string[]]$InputFiles=@(),
    [string[]]$WriteScope=@(),
    [hashtable]$TaskEnvironment=@{},
    [switch]$NullRHI
)
. "$PSScriptRoot/common.ps1"
$run=NewRun $EvidenceRoot
$m=@{schema='ue427-run-manifest-v1';status='error';errors=@();run=$run;task_kind=$TaskKind;write_scope=@($WriteScope);input_before=@();input_after=@()}
try {
    $Project=FullFile $Project; $m.project=Identity $Project; $m.engine=EngineIdentity $Engine
    if ([IO.Path]::GetExtension($Project) -ne '.uproject') { throw 'Explicit .uproject required' }
    $m.runner=Identity $PSCommandPath; $m.shared_runner=Identity "$PSScriptRoot/common.ps1"
    if ($TaskKind -eq 'Write' -and !$WriteScope.Count) { throw 'Write requires explicit authorized package scope' }
    if ($TaskKind -eq 'ReadOnly' -and $WriteScope.Count) { throw 'ReadOnly cannot declare write scope' }
    if ($Commandlet -eq 'BlueprintReadOnly') {
        if ($TaskKind -ne 'ReadOnly' -or !$InputFiles.Count) { throw 'Reader requires ReadOnly and explicit target files' }
        foreach ($a in $TaskArguments) { if ($a -notmatch '^-(Asset=.+|Summary$|Graph=.+|MaxNodes=\d+$|MaxPins=\d+$)') { throw "Unsupported reader argument: $a" } }
    }
    if ($Commandlet -eq 'BlueprintInspect') {
        foreach ($a in $TaskArguments) { if ($a -notmatch '^-(Mode=(create|verify)$|DisposableHost$)') { throw "Unsupported fixture argument: $a" } }
        if ('-Mode=create' -in $TaskArguments -and $TaskKind -ne 'Write') { throw 'Fixture create requires Write intent' }
    }
    if ($Commandlet -eq 'pythonscript' -and $TaskArguments.Count) { throw 'Python accepts Script/TaskEnvironment, not extra command-line task arguments' }
    foreach ($a in $TaskArguments) {
        if ($a -match '[\r\n"\s]' -or $a -notmatch '^-[A-Za-z][A-Za-z0-9]*(=.+)?$' -or $a -match '^-(run|Output|abslog|log|script|PLUGIN|ExecCmds)(=|$)') { throw "Reserved/invalid task argument: $a" }
    }
    $m.input_before=@($InputFiles | ForEach-Object { Identity $_ })
    $editor=FullFile (Join-Path $Engine 'Engine/Binaries/Win64/UE4Editor-Cmd.exe')
    $argv=@($Project,"-run=$Commandlet")
    if ($Plugin) {
        $Plugin=FullFile $Plugin
        if (!$BuildManifest) { throw 'Plugin execution requires successful build manifest' }
        $bm=Get-Content -Raw -LiteralPath (FullFile $BuildManifest) | ConvertFrom-Json
        if ($bm.status -ne 'ok' -or $bm.engine.version_file.sha256 -ne $m.engine.version_file.sha256 -or $bm.engine.modules.sha256 -ne $m.engine.modules.sha256) { throw 'Build engine mismatch or failed build' }
        $m.source=SourceIdentity $Plugin
        if ((IdentityListKey $m.source) -ne (IdentityListKey $bm.source)) { throw 'Plugin source differs from successful build' }
        if ((Identity $bm.binary.path).sha256 -ne $bm.binary.sha256 -or (Identity $bm.discovery.path).sha256 -ne $bm.discovery.sha256) { throw 'Built DLL/discovery changed' }
        $m.build_manifest=Identity $BuildManifest; $m.plugin_binary=Identity $bm.binary.path
        $pluginName=[IO.Path]::GetFileNameWithoutExtension($Plugin)
        $argv+="-PLUGIN=$Plugin"
        $argv+="-EnablePlugins=$pluginName"
    } elseif ($Commandlet -ne 'pythonscript') { throw 'Explicit plugin and build manifest required' }
    $folder=if ($Commandlet -eq 'BlueprintReadOnly') {'BlueprintInspectReports'} elseif ($Commandlet -eq 'BlueprintInspect') {'SkillSmokeReports'} else {'PythonTaskReports'}
    $reportDir=Join-Path (Split-Path $Project) "Saved/$folder"
    New-Item -ItemType Directory -Force -Path $reportDir | Out-Null
    $report=Join-Path $reportDir ((Split-Path $run -Leaf)+'.json')
    if (Test-Path -LiteralPath $report) { throw 'Existing report refused' }
    $log=Join-Path $run 'editor.log'; $m.report=$report; $m.log=$log
    $environment=@{'UE-LocalDataCachePath'=(Join-Path $EvidenceRoot 'DDC'); 'UE-SharedDataCachePath'='None'}
    foreach ($k in $TaskEnvironment.Keys) { if ($k -notmatch '^UE427_' -or $k -eq 'UE427_TASK_REPORT') { throw 'Only task-specific UE427_ environment entries allowed' }; $environment[$k]=$TaskEnvironment[$k] }
    if ($Commandlet -eq 'pythonscript') {
        $Script=FullFile $Script; $m.script=Identity $Script
        # TaskKind records caller-declared intent; arbitrary Python is NOT proven read-only.
        $m.readonly_attestation='Python intent is caller-reviewed, not inferred from script/task parameters'
        $argv+="-script=$Script"; $environment.UE427_TASK_REPORT=$report
    } else { $argv+="-Output=$report" }
    $argv+=@($TaskArguments)+@('-unattended','-nop4','-nosplash','-ddc=NoShared',"-abslog=$log")
    if ($NullRHI) { $argv+='-NullRHI' }
    $m.process_check=CheckProcesses $Project
    NewJson (Join-Path $run 'invocation.json') @{binary=$editor;argv=$argv;report=$report;input_before=$m.input_before}
    $m.process=InvokeRecorded $editor $argv $run $environment
    if ($m.process.exit_code -ne 0) { $m.errors+="Editor failed: $($m.process.exit_code)" }
    $m.normal_shutdown=$false
    if (Test-Path -LiteralPath $log) {
        $text=Get-Content -Raw -LiteralPath $log
        $m.normal_shutdown=($text -match 'LogExit: Editor shut down' -and $text -match 'LogExit: Exiting\.' -and $text -notmatch 'Fatal error:|Unhandled Exception|EXCEPTION_ACCESS_VIOLATION')
    }
    if (!$m.normal_shutdown) { $m.errors+='Normal shutdown missing or fatal/crash found' }
    try {
        if (!(Test-Path -LiteralPath $report -PathType Leaf)) { throw 'Missing completion report' }
        $m.report_identity=Identity $report
        if ((Get-Item -LiteralPath $report).Length -gt 16MB) { throw 'Report exceeds 16MiB' }
        $r=Get-Content -Raw -LiteralPath $report | ConvertFrom-Json
        $m.completion=@{schema=$r.schema;status=$r.status;errors=$r.errors;requested_scope_complete=$r.requested_scope_complete;modified=$r.modified;saved=$r.saved}
        if ($r.schema -isnot [string] -or $r.status -isnot [string] -or $r.requested_scope_complete -isnot [bool] -or
            $r.schema -ne $ExpectedSchema -or $r.status -ne 'ok' -or $r.errors -isnot [array] -or $r.errors.Count -or $r.requested_scope_complete -ne $true) { throw 'Report schema/status/errors/completeness rejected' }
        if ($r.modified -isnot [array] -or $r.saved -isnot [array]) { throw 'Missing modified/saved arrays' }
        foreach ($entry in @($r.modified)+@($r.saved)) { if ($entry -isnot [string]) { throw 'modified/saved entries must be package strings' } }
        if ($TaskKind -eq 'ReadOnly' -and ($r.modified.Count -or $r.saved.Count)) { throw 'ReadOnly report claims writes' }
        if ($TaskKind -eq 'Write') { foreach ($p in @($r.modified)+@($r.saved)) { if ($p -notin $WriteScope) { throw "Reported write outside scope: $p" } } }
    } catch { $m.errors+=$_.Exception.Message }
    if (!$m.errors.Count) { $m.status='ok' }
} catch { $m.errors+=$_.Exception.Message }
finally {
    try {
        $m.input_after=@($InputFiles | ForEach-Object { Identity $_ })
        $m.inputs_unchanged=((IdentityListKey $m.input_before) -eq (IdentityListKey $m.input_after))
        if ($TaskKind -eq 'ReadOnly' -and !$m.inputs_unchanged) { $m.status='error'; $m.errors+='Input files changed' }
    } catch { $m.status='error'; $m.errors+=$_.Exception.Message }
    NewJson (Join-Path $run 'manifest.json') $m; Write-Output $run
}
if ($m.status -ne 'ok') { throw ($m.errors -join '; ') }
