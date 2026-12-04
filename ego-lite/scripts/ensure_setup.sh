#!/usr/bin/env bash
set -u

SKILL_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# The desktop app registers ego-browser on PATH during first-run onboarding.
if command -v ego-browser >/dev/null 2>&1; then
  exit 0
fi

fail() {
  printf 'ego-lite setup: %s\n' "$*" >&2
  exit 1
}

os="$(uname -s 2>/dev/null || true)"
case "$os" in
  Darwin)
    case "$(uname -m 2>/dev/null || true)" in
      arm64|aarch64) installer_url='https://cdn.ego.app/setup/macos/arm64/egolite-Y7MbxKIuhzFB.dmg' ;;
      *) installer_url='https://cdn.ego.app/setup/macos/x64/egolite-Y7MbxKIuhzFB.dmg' ;;
    esac
    installer_name='ego-lite.dmg'
    ;;
  MINGW*|MSYS*|CYGWIN*)
    installer_url='https://cdn.ego.app/setup/windows/x64/egoliteSetup-Y7MbxKIuhzFB.exe'
    installer_name='ego-lite-setup.exe'
    ;;
  *)
    fail "unsupported operating system '$os'. Ego Lite currently provides macOS and Windows desktop clients; see https://lite.ego.app/ for supported downloads."
    ;;
esac

command -v curl >/dev/null 2>&1 || fail "curl is unavailable. Install curl, then rerun this script."

# Keep the installer outside the workspace and reuse a completed download.
download_dir="${HOME:-}/Downloads"
[ -n "${HOME:-}" ] || fail "HOME is not set, so a safe installer location cannot be selected."
mkdir -p "$download_dir" || fail "cannot create installer directory '$download_dir'. Check directory permissions."
installer_path="$download_dir/$installer_name"

if [ ! -s "$installer_path" ]; then
  printf 'Downloading the official Ego Lite desktop installer...\n' >&2
  if ! curl --fail --location --retry 3 --connect-timeout 15 --max-time 600 --output "$installer_path" "$installer_url"; then
    rm -f "$installer_path"
    fail "download failed. Check network access and HTTP_PROXY/HTTPS_PROXY, then retry. Source: $installer_url"
  fi
fi

printf 'Downloaded official installer: %s\n' "$installer_path" >&2
printf 'Complete the graphical Ego Lite installation and first-run onboarding manually. Import your Chrome profile if you want to use its existing login sessions. The app registers ego-browser on PATH after onboarding. Then open a new terminal and rerun: bash "%s"\n' "$SKILL_DIR/ensure_setup.sh" >&2
exit 1
