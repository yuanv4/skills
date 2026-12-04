#!/usr/bin/env bash
set -u

# A working installation is sufficient; keep repeat invocations silent and idempotent.
if command -v sim-use >/dev/null 2>&1; then
  exit 0
fi

fail() {
  printf 'sim-use setup: %s\n' "$*" >&2
  exit 1
}

os="$(uname -s 2>/dev/null || true)"
if [ "$os" != "Darwin" ]; then
  fail "unsupported host '$os'. This setup installs via Homebrew and currently supports macOS only. Run this skill on a supported macOS host."
fi

command -v adb >/dev/null 2>&1 || fail "adb is unavailable. Install Android SDK Platform-Tools and ensure adb is on PATH."

adb_output="$(adb devices 2>&1)" || fail "'adb devices' failed: $adb_output. Start the Android emulator or connect and authorize a device, then retry."
if ! printf '%s\n' "$adb_output" | awk 'NR > 1 && $2 == "device" { found=1 } END { exit !found }'; then
  fail "no authorized Android device/emulator is connected. Start one and confirm it appears as 'device' in 'adb devices', then retry."
fi

command -v brew >/dev/null 2>&1 || fail "Homebrew is unavailable. Install Homebrew, then retry."

run_brew_limited() {
  # macOS ships Perl. Bound each Homebrew operation and terminate it on timeout.
  perl -e '
    use POSIX qw(setpgid);
    my $limit = 300;
    my $pid = fork();
    die "cannot fork: $!\n" unless defined $pid;
    if ($pid == 0) { setpgid(0, 0); exec @ARGV or die "cannot exec: $!\n"; }
    setpgid($pid, $pid);
    $SIG{ALRM} = sub { kill "TERM", -$pid; die "timed out after ${limit}s\n" };
    alarm $limit;
    waitpid($pid, 0);
    alarm 0;
    exit(($? == -1) ? 1 : ($? >> 8));
  ' "$@"
}

printf 'sim-use is missing; installing from the official Homebrew tap...\n' >&2
# Homebrew/curl inherit HTTP_PROXY and HTTPS_PROXY from this shell. Disable auto-update,
# limit retries, and cap each network operation at five minutes.
if ! HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_CURL_RETRIES=2 run_brew_limited brew tap lycorp-jp/tap; then
  fail "Homebrew could not add lycorp-jp/tap or timed out after 300 seconds. Check network access, proxy settings (HTTP_PROXY/HTTPS_PROXY), and tap trust policy."
fi
if ! HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_CURL_RETRIES=2 run_brew_limited brew install lycorp-jp/tap/sim-use; then
  fail "Homebrew could not install sim-use or timed out after 300 seconds. Check network access, proxy settings (HTTP_PROXY/HTTPS_PROXY), and Homebrew diagnostics, then resolve the issue before retrying."
fi

command -v sim-use >/dev/null 2>&1 || fail "installation finished but sim-use is still missing from PATH; check Homebrew's bin directory and shell PATH."
