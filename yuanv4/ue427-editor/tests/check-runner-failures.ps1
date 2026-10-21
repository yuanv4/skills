#requires -Version 7.0
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Engine,[Parameter(Mandatory)][string]$Project,[Parameter(Mandatory)][string]$EvidenceRoot,
      [string[]]$Cases=@('missing','malformed','wrong-schema','wrong-field-types','incomplete','error-status-exit0','claims-write','nonzero','premature-exit'))
$ErrorActionPreference='Stop'
$runner=Join-Path $PSScriptRoot '../scripts/run-commandlet.ps1'
. (Join-Path $PSScriptRoot '../scripts/common.ps1')
New-Item -ItemType Directory -Path $EvidenceRoot | Out-Null # new directory only
$results=@()
$expected=@{missing='Missing completion';malformed='JSON';'wrong-schema'='schema';'wrong-field-types'='completeness';incomplete='completeness';'error-status-exit0'='status';'claims-write'='claims writes';nonzero='Editor failed';'premature-exit'='shutdown'}
foreach ($case in $Cases) {
    if (!$expected.ContainsKey($case)) { throw "Unknown case: $case" }
    $caseRoot=Join-Path $EvidenceRoot $case
    $rejected=$false
    try {
        & $runner -Engine $Engine -Project $Project -Commandlet pythonscript -TaskKind ReadOnly -ExpectedSchema ue427-python-task-v1 -EvidenceRoot $caseRoot -Script (Join-Path $PSScriptRoot 'runner-failure-task.py') -TaskEnvironment @{UE427_NEGATIVE_CASE=$case} -InputFiles @($Project) -NullRHI | Out-Null
    } catch { $rejected=$true }
    $manifest=@(Get-ChildItem -Path "$caseRoot/run-*/manifest.json")
    if ($manifest.Count -ne 1) { throw "Expected one preserved manifest: $case" }
    $m=Get-Content -Raw -LiteralPath $manifest[0].FullName | ConvertFrom-Json
    if (!$rejected -or $m.status -ne 'error' -or !$m.inputs_unchanged -or ($m.errors -join ';') -notmatch $expected[$case]) { throw "Negative case not rejected for expected reason: $case; $($m.errors)" }
    if ($case -eq 'premature-exit' -and $m.normal_shutdown) { throw 'Abrupt exit incorrectly accepted as normal shutdown' }
    $results+=@{case=$case;status='passed';manifest=$manifest[0].FullName;exit=$m.process.exit_code;errors=$m.errors}
}
# CREATE_NEW output refusal is tested on the actual shared writer, hash sentinel preserved.
$existing=Join-Path $EvidenceRoot 'existing.json'
NewJson $existing @{sentinel='preserve'}
$before=(Identity $existing).sha256
$rejected=$false
try { NewJson $existing @{sentinel='overwrite'} } catch { $rejected=$true }
if (!$rejected -or (Identity $existing).sha256 -ne $before) { throw 'Existing output was overwritten' }
$results+=@{case='existing-output-create-new';status='passed';sha256=$before}
NewJson (Join-Path $EvidenceRoot 'results.json') @{status='ok';cases=$results}
Write-Output "Runner negative cases passed: $($results.Count)"
