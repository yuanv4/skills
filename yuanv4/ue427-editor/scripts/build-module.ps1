#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Engine,
    [Parameter(Mandatory)][string]$Project,
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z][A-Za-z0-9_]*$')][string]$Module,
    [Parameter(Mandatory)][string]$Plugin,
    [Parameter(Mandatory)][string]$EvidenceRoot,
    [string]$Target='UE4Editor'
)
. "$PSScriptRoot/common.ps1"
$run = NewRun $EvidenceRoot
$m = @{schema='ue427-build-manifest-v1'; status='error'; errors=@(); run=$run; module=$Module}
try {
    $Project=FullFile $Project; $Plugin=FullFile $Plugin
    if ([IO.Path]::GetExtension($Project) -ne '.uproject' -or [IO.Path]::GetExtension($Plugin) -ne '.uplugin') { throw 'Explicit .uproject and .uplugin required' }
    $pluginRoot=[IO.Path]::GetFullPath((Join-Path (Split-Path $Project) 'Plugins')).TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
    if (!$Plugin.StartsWith($pluginRoot,[StringComparison]::OrdinalIgnoreCase)) { throw 'Build plugin must be inside the explicit host project Plugins directory' }
    $m.runner=Identity $PSCommandPath; $m.shared_runner=Identity "$PSScriptRoot/common.ps1"
    if ($Target -notmatch '^[A-Za-z][A-Za-z0-9_]*Editor$') { throw 'Target must be UE4Editor or an explicit project Editor target' }
    $m.project=Identity $Project; $m.engine=EngineIdentity $Engine
    $m.source=SourceIdentity $Plugin; $m.process_check=CheckProcesses $Project
    $descriptor=Get-Content -Raw -LiteralPath $Plugin | ConvertFrom-Json
    if ($Module -notin @($descriptor.Modules.Name)) { throw 'Module missing from explicit plugin descriptor' }
    $ubt=FullFile (Join-Path $Engine 'Engine/Binaries/DotNET/UnrealBuildTool.exe')
    $log=Join-Path $run 'build.log'
    $argv=@($Target,'Win64','Development',"-Project=$Project","-Module=$Module",'-NoEngineChanges','-NoHotReload','-NoHotReloadFromIDE',"-Log=$log")
    NewJson (Join-Path $run 'invocation.json') @{binary=$ubt;argv=$argv;source=$m.source;engine=$m.engine}
    $m.process=InvokeRecorded $ubt $argv $run
    if ($m.process.exit_code -ne 0) { throw "UBT failed: $($m.process.exit_code); inspect preserved artifacts before retry" }
    $after=SourceIdentity $Plugin
    if ((IdentityListKey $after) -ne (IdentityListKey $m.source)) { throw 'Source changed during build' }
    $bin=Join-Path (Split-Path $Plugin) 'Binaries/Win64'
    $dll=FullFile (Join-Path $bin "UE4Editor-$Module.dll")
    $m.binary=Identity $dll
    $modules=Join-Path $bin 'UE4Editor.modules'
    if (!(Test-Path -LiteralPath $modules)) {
        $engineModules=Get-Content -Raw -LiteralPath $m.engine.modules.path | ConvertFrom-Json
        if (!$engineModules.BuildId) { throw 'Engine BuildId missing' }
        NewJson $modules @{BuildId=$engineModules.BuildId; Modules=@{$Module=[IO.Path]::GetFileName($dll)}}
        $m.discovery_manifest_created=$true
    }
    $discovery=Get-Content -Raw -LiteralPath $modules | ConvertFrom-Json
    $engineDiscovery=Get-Content -Raw -LiteralPath $m.engine.modules.path | ConvertFrom-Json
    if ($discovery.BuildId -ne $engineDiscovery.BuildId -or $discovery.Modules.$Module -ne [IO.Path]::GetFileName($dll)) { throw 'Discovery identity mismatch; do not rewrite stale manifests' }
    $m.discovery=Identity $modules; $m.status='ok'
} catch { $m.errors+= $_.Exception.Message }
finally { NewJson (Join-Path $run 'manifest.json') $m; Write-Output $run }
if ($m.status -ne 'ok') { throw ($m.errors -join '; ') }
