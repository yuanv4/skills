---
name: sim-use
description: Use when operating, testing, or verifying app UI on a local Android emulator or physical device; covers screen inspection and UI actions through sim-use and adb.
---

# sim-use: drive Android UI

## Required first step

At the first tool call for every task, run `bash scripts/ensure_setup.sh` from this skill directory. If it fails or reports an unsupported environment, stop immediately and tell the user the reported cause. Do not retry setup or continue with device actions until the user resolves it.

The script exits silently when `sim-use` is already on `PATH`. When missing, it supports macOS with Homebrew, `adb`, and at least one authorized connected Android device/emulator. It installs from the official `lycorp-jp/tap` Homebrew tap. Run `sim-use android init --device <serial>` once per target device to install/prepare its bridge.

## Compact command reference

Discover the serial with `adb devices` or `sim-use android devices`, then include `--device <serial>` in device-scoped commands. Prefer the compact outline for locating controls; inspect one element and act, instead of repeatedly capturing screenshots or dumping full accessibility XML.

| Goal | Command |
|---|---|
| Compact screen outline | `sim-use ui --device <serial>` |
| JSON outline without raw tree | `sim-use ui --json --no-raw --device <serial>` |
| Tap an outline alias | `sim-use tap @3 --device <serial>` |
| Tap coordinates | `sim-use tap -x 120 -y 240 --device <serial>` |
| Type into focused field | `sim-use type 'sample text' --device <serial>` |
| Swipe | `sim-use swipe --from 200,700 --to 200,250 --device <serial>` |
| Initialize Android bridge | `sim-use android init --device <serial>` |
| List Android devices | `sim-use android devices` |
| Check bridge | `sim-use android ping --device <serial>` |

`sim-use`'s current documented CLI does not provide an app-launch subcommand. To start an installed package, use Android's `monkey` utility through ADB:

```bash
adb -s <serial> shell monkey -p <package.name> 1
```

Verify resulting UI with `sim-use ui --device <serial>`. If a flag or command differs on the installed version, consult `sim-use <command> --help` before proceeding; do not guess flags.

## Human intervention

For login risk checks, image CAPTCHAs, biometric authentication, or payment confirmation, stop automation immediately. Tell the user to complete the step manually in the emulator/device window, wait for their confirmation, then inspect the UI again and continue. Do not loop or repeatedly retry these steps.

## Temporary output

Keep screenshots, logs, and other temporary outputs out of the project workspace. If a command requires a file, place it under `/tmp` and remove it when the task ends, including after errors.

## Setup helper

Run [`scripts/ensure_setup.sh`](scripts/ensure_setup.sh) as the required first step for every new task; it checks prerequisites and installs `sim-use` only when absent.
