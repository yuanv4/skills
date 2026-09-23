#!/usr/bin/env bash
# <legacy-tool>-api.sh — REST client for the single-host <legacy-tool> on cloud-host.
#
# Why this exists: <legacy-tool> has no published CLI for resource work, and its routes
# are split across /read, /write and /execute in a way that is easy to get wrong
# from memory (e.g. CheckStackForUpdate lives under /write, not /execute).
#
# Usage:
#   <legacy-tool>-api.sh call <read|write|execute> <Operation> ['{"json":"body"}']
#   <legacy-tool>-api.sh servers
#   <legacy-tool>-api.sh stacks
#   <legacy-tool>-api.sh containers
#   <legacy-tool>-api.sh health
#   <legacy-tool>-api.sh check <stack>            # update detection, no deploy
#   <legacy-tool>-api.sh deploy <stack>
#   <legacy-tool>-api.sh logs <stack> [tail]
#   <legacy-tool>-api.sh clogs <container> [tail] # container logs (no secrets leakage)
#
# Credentials (never printed, never placed in argv):
#   <LEGACY_TOOL>_PASSWORD -> <LEGACY_TOOL>_PASSWORD_FILE -> read over ssh from
#   /home/<user>/<legacy-tool>-deploy/INITIAL_ADMIN_PASSWORD.txt on cloud-host.
# The JWT is cached (0600) and refreshed on expiry; Core rate-limits logins
# to 5 attempts / 15s, so do not loop on login.
set -euo pipefail

BASE="${<LEGACY_TOOL>_URL:-http://<tailnet-ip>:9120}"
SSH_HOST="${<LEGACY_TOOL>_SSH_HOST:-<cloud-host>}"
REMOTE_PW="${<LEGACY_TOOL>_REMOTE_PASSWORD_FILE:-/home/<user>/<legacy-tool>-deploy/INITIAL_ADMIN_PASSWORD.txt}"
USERNAME="${<LEGACY_TOOL>_USERNAME:-admin}"
TIMEOUT="${<LEGACY_TOOL>_TIMEOUT:-120}"
SERVER_NAME="${<LEGACY_TOOL>_SERVER:-cloud-host}"
CACHE_DIR="${XDG_CACHE_HOME:-$HOME/.cache}/<legacy-tool>-ops"
JWT_CACHE="$CACHE_DIR/jwt"

command -v jq >/dev/null 2>&1 || { echo "<legacy-tool>-api: jq is required" >&2; exit 2; }

TMPDIR_RUN=""
cleanup() {
  # NB: must not return non-zero, or the EXIT trap becomes the script's status.
  if [ -n "$TMPDIR_RUN" ]; then rm -rf "$TMPDIR_RUN"; fi
  return 0
}
trap cleanup EXIT

workdir() {
  if [ -z "$TMPDIR_RUN" ]; then TMPDIR_RUN="$(mktemp -d)"; chmod 700 "$TMPDIR_RUN"; fi
  printf '%s' "$TMPDIR_RUN"
}

ssh_do() {
  if [ -n "${<LEGACY_TOOL>_SSH_OPTS:-}" ]; then
    # shellcheck disable=SC2086
    ssh $<LEGACY_TOOL>_SSH_OPTS -o BatchMode=yes -o ConnectTimeout=10 "$SSH_HOST" "$1"
  elif [ -r "$HOME/.ssh/config" ]; then
    # -F is deliberate: the system ssh config on this desktop is unreadable by
    # ssh (Bad owner or permissions), which breaks plain `ssh <host>`.
    ssh -F "$HOME/.ssh/config" -o BatchMode=yes -o ConnectTimeout=10 "$SSH_HOST" "$1"
  else
    ssh -o BatchMode=yes -o ConnectTimeout=10 "$SSH_HOST" "$1"
  fi
}

password() {
  if [ -n "${<LEGACY_TOOL>_PASSWORD:-}" ]; then printf '%s' "$<LEGACY_TOOL>_PASSWORD"; return 0; fi
  if [ -n "${<LEGACY_TOOL>_PASSWORD_FILE:-}" ] && [ -r "$<LEGACY_TOOL>_PASSWORD_FILE" ]; then
    tr -d '\r\n' < "$<LEGACY_TOOL>_PASSWORD_FILE"; return 0
  fi
  ssh_do "cat '$REMOTE_PW'" | tr -d '\r\n'
}

login() {
  local pw; pw="$(password)"
  [ -n "$pw" ] || { echo "<legacy-tool>-api: could not read the admin password" >&2; exit 2; }
  local dir; dir="$(workdir)"
  # Body goes through a 0600 file so the password never appears in argv.
  jq -nc --arg u "$USERNAME" --arg p "$pw" '{username:$u,password:$p}' > "$dir/login.json"
  chmod 600 "$dir/login.json"
  local res
  res="$(curl -sS -m "$TIMEOUT" --noproxy '*' -X POST "$BASE/auth/login/LoginLocalUser" \
    -H 'Content-Type: application/json' --data-binary "@$dir/login.json" || true)"
  rm -f "$dir/login.json"
  local jwt; jwt="$(printf '%s' "$res" | jq -r '.data.jwt // empty' 2>/dev/null || true)"
  if [ -z "$jwt" ]; then
    echo "<legacy-tool>-api: login failed: $(printf '%s' "$res" | jq -c '{type,error:(.error//.message)}' 2>/dev/null || printf '%.300s' "$res")" >&2
    exit 3
  fi
  printf '%s' "$jwt"
}

token() {
  if [ -s "$JWT_CACHE" ] && [ -z "$(find "$JWT_CACHE" -mmin +360 2>/dev/null)" ]; then
    cat "$JWT_CACHE"; return 0
  fi
  mkdir -p "$CACHE_DIR"; chmod 700 "$CACHE_DIR"
  local jwt; jwt="$(login)"
  printf '%s' "$jwt" > "$JWT_CACHE"; chmod 600 "$JWT_CACHE"
  printf '%s' "$jwt"
}

# call <group> <Operation> [body] — body/JWT stay out of argv via a curl config.
call() {
  local group="$1" op="$2" body="${3:-{\}}"
  local dir; dir="$(workdir)"
  local attempt out jwt
  for attempt in 1 2; do
    jwt="$(token)"
    printf '%s' "$body" > "$dir/body"; chmod 600 "$dir/body"
    {
      printf 'url = "%s/%s/%s"\n' "$BASE" "$group" "$op"
      printf 'request = "POST"\n'
      printf 'header = "Content-Type: application/json"\n'
      printf 'header = "Authorization: Bearer %s"\n' "$jwt"
      printf 'data-binary = "@%s"\n' "$dir/body"
    } > "$dir/curl.cfg"
    chmod 600 "$dir/curl.cfg"
    out="$(curl -sS -m "$TIMEOUT" --noproxy '*' --fail-with-body -K "$dir/curl.cfg" 2>/dev/null || true)"
    if printf '%s' "$out" | grep -qi 'unauthorized\|invalid token\|token expired\|missing jwt'; then
      rm -f "$JWT_CACHE"          # stale cache: drop it and retry exactly once
      continue
    fi
    break
  done
  rm -f "$dir/body" "$dir/curl.cfg"
  printf '%s' "$out"
}

server_id() {
  call read ListServers '{}' | jq -r --arg n "$SERVER_NAME" '.[] | select(.name==$n) | (.id // ._id)' | head -1
}

cmd="${1:-health}"; shift || true

case "$cmd" in
  call)
    group="${1:?usage: <legacy-tool>-api.sh call <read|write|execute> <Operation> [body]}"; shift
    op="${1:?usage: <legacy-tool>-api.sh call <group> <Operation> [body]}"; shift || true
    call "$group" "$op" "${1:-{\}}"
    ;;

  servers)
    call read ListServers '{}' | jq -r '.[] | "\(.name)\tstate=\(.info.state)\tid=\(.id // ._id)"'
    ;;

  stacks)
    # state/services live only in ListStacks; the config lives only in
    # ListFullStacks. Join them on name.
    # Note the id shape differs: ListStacks -> "id": "<hex>",
    # ListFullStacks -> "_id": {"$oid": "<hex>"}.
    d="$(workdir)"
    call read ListStacks '{}' > "$d/stacks.json"
    call read ListFullStacks '{}' > "$d/full.json"
    jq -nr --slurpfile s "$d/stacks.json" --slurpfile f "$d/full.json" '
      $s[0][] as $st |
      ($f[0][] | select(.name == $st.name)) as $cf |
      [$st.name,
       $st.info.state,
       (($st.info.services // []) | map(.service) | join(",")),
       (if (($st.info.services // []) | map(.update_available // false) | any)
        then "UPDATE-AVAILABLE" else "-" end),
       ("auto_update=" + ($cf.config.auto_update | tostring)),
       ("auto_pull="   + ($cf.config.auto_pull   | tostring)),
       ("poll="        + ($cf.config.poll_for_updates | tostring)),
       ("env=" + (($cf.config.environment // "") | length | tostring) + "chars"),
       $cf.config.run_directory] | @tsv'
    ;;

  containers)
    call read ListContainers "$(jq -nc --arg s "$SERVER_NAME" '{server:$s}')" \
      | jq -r '.[] | "\(.name)\t\(.state // .status)\t\(.image)"'
    ;;

  health)
    echo "== servers =="
    call read ListServers '{}' | jq -r '.[] | "  \(.name)\t\(.info.state)"'
    echo "== stacks =="
    call read ListStacks '{}' | jq -r '.[] | "  \(.name)\t\(.info.state)\tservices=\((.info.services // []) | length)"'
    echo "== containers (running) =="
    call read ListContainers "$(jq -nc --arg s "$SERVER_NAME" '{server:$s}')" \
      | jq -r '[.[] | select((.state // "") == "running")] | "  running=\(length)"'
    printf '%s\n' "== note =="
    printf '%s\n' "  Schedules (daily): 01:00 Backup Core Database | 03:00 Global Auto Update | 06:00 Rotate Server Keys"
    ;;

  check)
    stack="${1:?usage: <legacy-tool>-api.sh check <stack>}"
    call write CheckStackForUpdate "$(jq -nc --arg s "$stack" '{stack:$s,skip_auto_update:true}')" \
      | jq -r '.services[]? | "\(.service)\t\(.image)\tupdate_available=\(.update_available)"'
    ;;

  deploy)
    stack="${1:?usage: <legacy-tool>-api.sh deploy <stack>}"
    call execute DeployStack "$(jq -nc --arg s "$stack" '{stack:$s}')"
    ;;

  logs)
    stack="${1:?usage: <legacy-tool>-api.sh logs <stack> [tail]}"; tail="${2:-100}"
    services="$(call read ListStacks '{}' | jq -c --arg s "$stack" '[.[] | select(.name==$s) | .info.services[]? | .service]')"
    call read GetStackLog "$(jq -nc --arg s "$stack" --argjson sv "$services" --argjson t "$tail" '{stack:$s,services:$sv,tail:$t}')"
    ;;

  clogs)
    cname="${1:?usage: <legacy-tool>-api.sh clogs <container> [tail]}"; tail="${2:-100}"
    call read GetContainerLog "$(jq -nc --arg s "$SERVER_NAME" --arg c "$cname" --argjson t "$tail" '{server:$s,container:$c,tail:$t}')"
    ;;

  *)
    sed -n '2,30p' "$0" >&2
    exit 2
    ;;
esac
