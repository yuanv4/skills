# Shared by the two narrow entry scripts. Requires PowerShell 7 on Windows.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
function FullFile([string]$Path) {
    if (![IO.Path]::IsPathFullyQualified($Path) -or !(Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Expected existing absolute file: $Path" }
    return (Get-Item -LiteralPath $Path).FullName
}
function Identity([string]$Path) {
    $p = FullFile $Path
    return @{path=$p; sha256=(Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash; bytes=(Get-Item -LiteralPath $p).Length}
}
function IdentityListKey($Items) {
    return (@($Items | ForEach-Object { "$($_.path)|$($_.sha256)|$($_.bytes)" }) -join "`n")
}
function NewJson([string]$Path, $Value) {
    $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::Read)
    try { $bytes = [Text.UTF8Encoding]::new($false).GetBytes(($Value | ConvertTo-Json -Depth 80)); $stream.Write($bytes,0,$bytes.Length) } finally { $stream.Dispose() }
}
function NewRun([string]$EvidenceRoot) {
    if (![IO.Path]::IsPathFullyQualified($EvidenceRoot)) { throw 'EvidenceRoot must be absolute' }
    $p = Join-Path $EvidenceRoot ('run-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $p | Out-Null
    return $p
}
function EngineIdentity([string]$Engine) {
    $version = FullFile (Join-Path $Engine 'Engine/Build/Build.version')
    $v = Get-Content -Raw -LiteralPath $version | ConvertFrom-Json
    if ($v.MajorVersion -ne 4 -or $v.MinorVersion -ne 27) { throw 'Requires engine 4.27' }
    return @{version=($v); version_file=(Identity $version); modules=(Identity (Join-Path $Engine 'Engine/Binaries/Win64/UE4Editor.modules'))}
}
function SourceIdentity([string]$Plugin) {
    if (!$Plugin) { return @() }
    $root = Split-Path (FullFile $Plugin)
    $files = @((Get-Item -LiteralPath $Plugin)) + @(Get-ChildItem -LiteralPath (Join-Path $root 'Source') -Recurse -File)
    return @($files | Sort-Object FullName | ForEach-Object { Identity $_.FullName })
}
function CheckProcesses([string]$Project) {
    # Never stop a process. Conservative UBT exclusion also prevents build/run overlap.
    $normalized=$Project.Replace('\','/')
    $found = @(Get-CimInstance Win32_Process | Where-Object {
        $_.Name -match '^(UnrealBuildTool|UnrealHeaderTool)(\.exe)?$' -or
        ($_.Name -match '^UE4Editor(-Cmd)?\.exe$' -and (!$_.CommandLine -or
            $_.CommandLine.Replace('\','/').IndexOf($normalized,[StringComparison]::OrdinalIgnoreCase) -ge 0 -or
            $_.CommandLine.IndexOf([IO.Path]::GetFileName($Project),[StringComparison]::OrdinalIgnoreCase) -ge 0))
    } | Where-Object {
        # CIM can retain an exited process with open handles. Ignore only a confirmed exit.
        try { !(Get-Process -Id $_.ProcessId -ErrorAction Stop).HasExited }
        catch { $_.FullyQualifiedErrorId -notlike 'NoProcessFoundForGivenId*' }
    } | Select-Object ProcessId,Name,CommandLine)
    if ($found.Count) { throw ('Conflicting/unknown Editor or build process: ' + ($found | ConvertTo-Json -Compress)) }
    return @()
}
function InvokeRecorded([string]$Binary, [string[]]$Argv, [string]$Run, [hashtable]$Environment=@{}) {
    $start = [Diagnostics.ProcessStartInfo]::new()
    $start.FileName = $Binary; $start.UseShellExecute=$false
    $start.RedirectStandardOutput=$true; $start.RedirectStandardError=$true
    foreach ($a in $Argv) { $start.ArgumentList.Add($a) }
    foreach ($k in $Environment.Keys) { $start.Environment[$k] = $Environment[$k] }
    $p = [Diagnostics.Process]::new(); $p.StartInfo=$start
    $began=[DateTime]::UtcNow.ToString('o')
    if (!$p.Start()) { throw 'Process did not start' }
    NewJson (Join-Path $Run 'process-start.json') @{binary=(Identity $Binary);argv=@($Argv);pid=$p.Id;parent_pid=$PID;started_utc=$began}
    $stdout=$p.StandardOutput.ReadToEndAsync(); $stderr=$p.StandardError.ReadToEndAsync()
    # Synchronous foreground execution: no timeout kill or background task service.
    # Finite wait overload observes process exit without .NET's infinite stream-drain wait.
    while (!$p.WaitForExit(1000)) { }
    # An abruptly exited child can leave an inherited pipe open in another process.
    # Bound pipe draining after exit; never wait forever for descendants or terminate them.
    $outDone=$stdout.Wait(2000); $errDone=$stderr.Wait(2000)
    [IO.File]::WriteAllText((Join-Path $Run 'stdout.log'), $(if ($outDone) {$stdout.GetAwaiter().GetResult()} else {'Console pipe remained open after process exit; see engine log.'}))
    [IO.File]::WriteAllText((Join-Path $Run 'stderr.log'), $(if ($errDone) {$stderr.GetAwaiter().GetResult()} else {'Console pipe remained open after process exit; see engine log.'}))
    $result=@{binary=(Identity $Binary); argv=@($Argv); pid=$p.Id; started_utc=$began; ended_utc=[DateTime]::UtcNow.ToString('o'); exit_code=$p.ExitCode; console_capture_complete=($outDone -and $errDone)}
    $p.Dispose()
    return $result
}
