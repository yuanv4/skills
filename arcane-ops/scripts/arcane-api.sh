#!/usr/bin/env bash
# Thin <legacy-controller> REST fallback for the <legacy-controller>-ops skill.
#
# Why this exists: the <legacy-controller> CLI has no `logs` command and its edge-tunnel
# proxy paths are incomplete, so the REST API is the contract of record.
#
# Usage:
#   <legacy-controller>-api.sh GET  /api/health
#   <legacy-controller>-api.sh GET  "/api/environments/$ENV_ID/containers"
#
# Key resolution (never printed): <LEGACY_CONTROLLER>_API_KEY -> <LEGACY_CONTROLLER>_API_KEY_FILE
# (default ~/.config/<legacy-controller>/manager.key) -> `api_key:` in the CLI's config.
set -euo pipefail

BASE="${<LEGACY_CONTROLLER>_URL:-http://<tailnet-ip>:3552}"

key_from_file() {
  [ -n "${1:-}" ] && [ -r "$1" ] && tr -d '\r\n' < "$1"
}

KEY="${<LEGACY_CONTROLLER>_API_KEY:-}"
if [ -z "$KEY" ]; then
  KEY="$(key_from_file "${<LEGACY_CONTROLLER>_API_KEY_FILE:-$HOME/.config/<legacy-controller>/manager.key}" || true)"
fi
if [ -z "$KEY" ]; then
  CLI_CFG="${<LEGACY_CONTROLLER>_CLI_CONFIG:-$HOME/.config/<legacy-controller>cli.yml}"
  if [ -r "$CLI_CFG" ]; then
    KEY="$(sed -n 's/^[[:space:]]*api_key:[[:space:]]*//p' "$CLI_CFG" | head -1 | tr -d '"'"'"'')"
  fi
fi
if [ -z "$KEY" ]; then
  echo "<legacy-controller>-api: no API key found; export <LEGACY_CONTROLLER>_API_KEY or write ${<LEGACY_CONTROLLER>_API_KEY_FILE:-$HOME/.config/<legacy-controller>/manager.key}" >&2
  exit 2
fi

METHOD="${1:?usage: <legacy-controller>-api.sh METHOD PATH}"
shift
REQ_PATH="${1:?usage: <legacy-controller>-api.sh METHOD PATH}"
shift || true

# --noproxy is deliberate: tailnet and LAN addresses must not go through the
# desktop HTTP proxy.
curl -sS --fail-with-body --max-time "${<LEGACY_CONTROLLER>_TIMEOUT:-30}" --noproxy '*' \
  -X "$METHOD" \
  -H "X-API-Key: $KEY" \
  -H 'Accept: application/json' \
  "${BASE}${REQ_PATH}" "$@"
