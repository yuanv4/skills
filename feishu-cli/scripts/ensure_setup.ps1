#!/usr/bin/env pwsh
$ErrorActionPreference = 'Stop'

function Write-Err([string]$Message) {
  Write-Error -Message $Message -ErrorAction Continue
}

$cmd = Get-Command lark-cli -ErrorAction SilentlyContinue
if (-not $cmd) {
  Write-Err 'feishu-cli setup: lark-cli was not found on PATH.'
  Write-Err 'Install it with: npm install -g @larksuite/cli'
  Write-Err 'Then initialize and sign in: lark-cli config init && lark-cli auth login'
  exit 1
}

$versionOut = (& lark-cli --version 2>&1 | Out-String).Trim()
if ($LASTEXITCODE -ne 0) {
  Write-Err "feishu-cli setup: failed to run 'lark-cli --version': $versionOut"
  exit 1
}

$whoamiRaw = (& lark-cli whoami 2>&1 | Out-String).Trim()
if ($LASTEXITCODE -ne 0) {
  Write-Err "feishu-cli setup: 'lark-cli whoami' failed. Run 'lark-cli config init' and 'lark-cli auth login'."
  Write-Err $whoamiRaw
  exit 1
}

try {
  $info = $whoamiRaw | ConvertFrom-Json
} catch {
  Write-Err "feishu-cli setup: unexpected output from 'lark-cli whoami': $whoamiRaw"
  exit 1
}

if (-not $info.appId) {
  Write-Err "feishu-cli setup: no app profile configured. Run 'lark-cli config init' then 'lark-cli auth login'."
  exit 1
}

if (-not $info.available) {
  $msg = if ($info.message) { $info.message } else { 'identity is not available' }
  Write-Err "feishu-cli setup: $msg. Run 'lark-cli auth login' (or check 'lark-cli doctor --offline')."
  exit 1
}

$userName = if ($info.onBehalfOf -and $info.onBehalfOf.userName) { $info.onBehalfOf.userName } else { '-' }
$tokenStatus = if ($info.tokenStatus) { $info.tokenStatus } else { 'unknown' }
Write-Output ("ok | {0} | brand={1} | profile={2} | identity={3} | user={4} | token={5}" -f $versionOut, $info.brand, $info.profile, $info.identity, $userName, $tokenStatus)
exit 0
