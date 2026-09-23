#!/usr/bin/env bash
# REST helper for cloud-host. Operational approval belongs to the caller.
# Never run with xtrace: raw API bodies and logs can contain secrets.
set -euo pipefail
umask 077

usage() {
  printf '%s\n' \
    'Usage: <legacy-tool>-api.sh [health|servers|stacks|containers]' \
    '       <legacy-tool>-api.sh logs <stack> [positive-tail]' \
    '       <legacy-tool>-api.sh clogs <container> [positive-tail]' \
    '       <legacy-tool>-api.sh check <stack>   # writes detection cache, never deploys' \
    '       <legacy-tool>-api.sh deploy <stack>  # mutation: obtain approval first' \
    '       <legacy-tool>-api.sh call <read|write|execute> <Operation> [JSON|@file]' \
    'Use @file for sensitive bodies; inline JSON is visible in shell argv/history.' \
    'See references/api.md for credentials, configuration and failure semantics.'
}
fail() { printf '<legacy-tool>-api: %s\n' "$*" >&2; exit 2; }

cmd="${1:-health}"
if (($#)); then shift; fi
case "$cmd" in
  -h|--help|help) usage; exit 0 ;;
  health|servers|stacks|containers) (($# == 0)) || fail 'unexpected arguments' ;;
  check|deploy) (($# == 1)) && [[ -n "$1" ]] || fail 'expected one stack name' ;;
  logs|clogs)
    (($# >= 1 && $# <= 2)) && [[ -n "$1" ]] || fail 'expected name and optional tail'
    [[ ${2:-100} =~ ^[1-9][0-9]*$ ]] || fail 'tail must be a positive integer'
    ;;
  call) (($# >= 2 && $# <= 3)) || fail 'expected group, operation and optional body' ;;
  *) usage >&2; exit 2 ;;
esac

for dep in curl jq sha256sum; do
  command -v "$dep" >/dev/null 2>&1 || fail "$dep is required"
done
BASE="${<LEGACY_TOOL>_URL:-http://<tailnet-ip>:9120}"
BASE="${BASE%/}"
# Only DNS/IPv4 endpoints and simple path prefixes; reject curl-config injection,
# URL credentials, query strings and fragments before reading credentials.
[[ $BASE =~ ^https?://[a-zA-Z0-9.-]+(:[0-9]+)?(/[a-zA-Z0-9._~/-]*)?$ ]] || fail 'invalid <LEGACY_TOOL>_URL'
SSH_HOST="${<LEGACY_TOOL>_SSH_HOST:-<cloud-host>}"
REMOTE_PW="${<LEGACY_TOOL>_REMOTE_PASSWORD_FILE:-/home/<user>/<legacy-tool>-deploy/INITIAL_ADMIN_PASSWORD.txt}"
USERNAME="${<LEGACY_TOOL>_USERNAME:-admin}"
TIMEOUT="${<LEGACY_TOOL>_TIMEOUT:-120}"
[[ $TIMEOUT =~ ^[1-9][0-9]*$ ]] || fail '<LEGACY_TOOL>_TIMEOUT must be a positive integer'
SERVER_NAME="${<LEGACY_TOOL>_SERVER:-cloud-host}"
CACHE_DIR="${XDG_CACHE_HOME:-$HOME/.cache}/<legacy-tool>-ops"
cache_key="$(printf '%s\n%s' "$BASE" "$USERNAME" | sha256sum)"
JWT_CACHE="$CACHE_DIR/jwt-${cache_key%% *}"

# Create once in the parent, NOT in $(workdir): subshell assignments disappear
# and previously left credential-bearing directories outside the EXIT cleanup.
TMPDIR_RUN="$(mktemp -d)"
cleanup() { rm -rf -- "$TMPDIR_RUN"; }
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

ssh_do() {
  local -a opts
  if [[ -n ${<LEGACY_TOOL>_SSH_OPTS:-} ]]; then
    read -r -a opts <<< "$<LEGACY_TOOL>_SSH_OPTS"
  elif [[ -r "$HOME/.ssh/config" ]]; then
    opts=(-F "$HOME/.ssh/config")
  else
    opts=(-F /dev/null)
  fi
  ssh "${opts[@]}" -o BatchMode=yes -o ConnectTimeout=10 -- "$SSH_HOST" "$1"
}

password() {
  if [[ -n ${<LEGACY_TOOL>_PASSWORD:-} ]]; then printf '%s' "$<LEGACY_TOOL>_PASSWORD"; return; fi
  if [[ -n ${<LEGACY_TOOL>_PASSWORD_FILE:-} ]]; then
    [[ -r $<LEGACY_TOOL>_PASSWORD_FILE ]] || fail '<LEGACY_TOOL>_PASSWORD_FILE is not readable'
    tr -d '\r\n' < "$<LEGACY_TOOL>_PASSWORD_FILE"
    return
  fi
  # POSIX shell single-quote escaping for the remote command (not local eval).
  local quoted="${REMOTE_PW//\'/\'\\\'\'}"
  ssh_do "cat -- '$quoted'" | tr -d '\r\n'
}

# request <url> <body-file> [jwt]. Never follow redirects or retry mutations.
# HTTP_STATUS is set in the current shell; response stays in a private file.
request() {
  local url="$1" body_file="$2" jwt="${3:-}" rc
  {
    printf 'url = "%s"\nrequest = "POST"\n' "$url"
    printf 'header = "Content-Type: application/json"\n'
    if [[ -n $jwt ]]; then printf 'header = "Authorization: Bearer %s"\n' "$jwt"; fi
  } > "$TMPDIR_RUN/curl.cfg"
  if HTTP_STATUS="$(curl -q -sS -m "$TIMEOUT" --noproxy '*' \
      --config "$TMPDIR_RUN/curl.cfg" --data-binary "@$body_file" \
      --output "$TMPDIR_RUN/response" --write-out '%{http_code}' \
      2> "$TMPDIR_RUN/curl.err")"; then
    return 0
  else
    rc=$?
    # Do not echo server bodies or curl diagnostics that may contain credentials.
    printf '<legacy-tool>-api: transport failed (curl exit %s); operation outcome may be unknown\n' "$rc" >&2
    return "$rc"
  fi
}

login() {
  local pw jwt
  pw="$(password)" || return $?
  [[ -n $pw ]] || fail 'could not read the admin password'
  # Password goes through stdin, not jq --arg (which exposes it in argv).
  printf '%s' "$pw" | jq -Rsc --arg u "$USERNAME" '{username:$u,password:.}' > "$TMPDIR_RUN/login.json" || return $?
  unset pw
  request "$BASE/auth/login/LoginLocalUser" "$TMPDIR_RUN/login.json" || return $?
  rm -f -- "$TMPDIR_RUN/login.json"
  [[ $HTTP_STATUS == 2[0-9][0-9] ]] || { printf '<legacy-tool>-api: login HTTP %s\n' "$HTTP_STATUS" >&2; return 3; }
  jwt="$(jq -er '.data.jwt | select(type == "string" and length > 0)' "$TMPDIR_RUN/response" 2>/dev/null)" || {
    printf '<legacy-tool>-api: login returned no JWT\n' >&2; return 3;
  }
  [[ $jwt =~ ^[A-Za-z0-9._-]+$ ]] || fail 'invalid JWT format'
  printf '%s' "$jwt"
}

token() {
  [[ ! -L $CACHE_DIR && ! -L $JWT_CACHE ]] || fail 'refusing symlinked credential cache'
  mkdir -p -- "$CACHE_DIR" || return $?
  chmod 700 "$CACHE_DIR" || return $?
  if [[ -s $JWT_CACHE ]] && [[ -z $(find "$JWT_CACHE" -mmin +360 -print) ]]; then
    chmod 600 "$JWT_CACHE" || return $?
    cat -- "$JWT_CACHE"
    return
  fi
  local jwt cache_tmp
  jwt="$(login)" || return $?
  cache_tmp="$(mktemp "$CACHE_DIR/.jwt.XXXXXX")" || return $?
  if ! printf '%s' "$jwt" > "$cache_tmp" || ! mv -f -- "$cache_tmp" "$JWT_CACHE"; then
    rm -f -- "$cache_tmp"
    return 3
  fi
  printf '%s' "$jwt"
}

call() {
  local group="$1" op="$2" body='{}' attempt jwt
  if (($# >= 3)); then body="$3"; fi
  [[ $group == read || $group == write || $group == execute ]] || fail 'invalid API group'
  [[ $op =~ ^[A-Za-z][A-Za-z0-9]*$ ]] || fail 'invalid operation name'
  printf '%s' "$body" | jq -se 'length == 1 and (.[0] | type == "object")' >/dev/null 2>&1 || fail 'body must be a JSON object'
  printf '%s' "$body" > "$TMPDIR_RUN/body.json"
  for attempt in 1 2; do
    jwt="$(token)" || return $?
    [[ $jwt =~ ^[A-Za-z0-9._-]+$ ]] || fail 'invalid cached JWT; remove this endpoint/user cache'
    request "$BASE/$group/$op" "$TMPDIR_RUN/body.json" "$jwt" || return $?
    if [[ $HTTP_STATUS == 401 ]]; then
      rm -f -- "$JWT_CACHE"
      if ((attempt == 1)); then continue; fi
    fi
    if [[ $HTTP_STATUS != 2[0-9][0-9] ]]; then
      printf '<legacy-tool>-api: %s/%s HTTP %s\n' "$group" "$op" "$HTTP_STATUS" >&2
      return 22
    fi
    jq -se 'length == 1' "$TMPDIR_RUN/response" >/dev/null 2>&1 || {
      printf '<legacy-tool>-api: API returned invalid JSON\n' >&2; return 3;
    }
    cat -- "$TMPDIR_RUN/response"
    return
  done
}

case "$cmd" in
  call)
    body='{}'
    if (($# >= 3)); then body="$3"; fi
    if [[ $body == @* ]]; then
      [[ -r ${body:1} ]] || fail 'body file is not readable'
      body="$(< "${body:1}")"
    fi
    call "$1" "$2" "$body"
    ;;
  servers)
    call read ListServers '{}' | jq -r '.[] | "\(.name)\tstate=\(.info.state)\tid=\(.id // ._id)"'
    ;;
  stacks)
    call read ListStacks '{}' > "$TMPDIR_RUN/stacks.json"
    call read ListFullStacks '{}' > "$TMPDIR_RUN/full.json"
    jq -nr --slurpfile s "$TMPDIR_RUN/stacks.json" --slurpfile f "$TMPDIR_RUN/full.json" '
      $s[0][] as $st |
      ([$f[0][] | select(.name == $st.name)] | first // {}) as $cf |
      [$st.name, $st.info.state,
       (($st.info.services // []) | map(.service) | join(",")),
       (if (($st.info.services // []) | map(.update_available // false) | any)
        then "UPDATE-AVAILABLE" else "-" end),
       ("auto_update=" + ($cf.config.auto_update | tostring)),
       ("auto_pull=" + ($cf.config.auto_pull | tostring)),
       ("poll=" + ($cf.config.poll_for_updates | tostring)),
       ("env=" + (($cf.config.environment // "") | length | tostring) + "chars"),
       $cf.config.run_directory] | @tsv'
    ;;
  containers)
    call read ListContainers "$(jq -nc --arg s "$SERVER_NAME" '{server:$s}')" |
      jq -r '.[] | "\(.name)\t\(.state // .status)\t\(.image)"'
    ;;
  health)
    echo '== servers =='
    call read ListServers '{}' | jq -r '.[] | "  \(.name)\t\(.info.state)"'
    echo '== stacks =='
    call read ListStacks '{}' | jq -r '.[] | "  \(.name)\t\(.info.state)\tservices=\((.info.services // []) | length)"'
    echo '== containers (running) =='
    call read ListContainers "$(jq -nc --arg s "$SERVER_NAME" '{server:$s}')" |
      jq -r '[.[] | select((.state // "") == "running")] | "  running=\(length)"'
    ;;
  check)
    call write CheckStackForUpdate "$(jq -nc --arg s "$1" '{stack:$s,skip_auto_update:true}')" |
      jq -r '.services[]? | "\(.service)\t\(.image)\tupdate_available=\(.update_available)"'
    ;;
  deploy)
    call execute DeployStack "$(jq -nc --arg s "$1" '{stack:$s}')"
    ;;
  logs)
    services="$(call read ListStacks '{}' | jq -ce --arg s "$1" '
      [.[] | select(.name==$s)] |
      if length == 1 then [.[0].info.services[]? | .service]
      else error("stack not found or ambiguous") end')"
    call read GetStackLog "$(jq -nc --arg s "$1" --argjson sv "$services" --argjson t "${2:-100}" '{stack:$s,services:$sv,tail:$t}')"
    ;;
  clogs)
    call read GetContainerLog "$(jq -nc --arg s "$SERVER_NAME" --arg c "$1" --argjson t "${2:-100}" '{server:$s,container:$c,tail:$t}')"
    ;;
esac
