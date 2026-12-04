---
name: ego-lite
description: Use when browsing with a local real login session, operating complex web apps, extracting dynamically rendered pages, or coordinating human-assisted browser automation through Ego Lite.
---

# Ego Lite browser automation

## Required setup and current reference

At the first tool call for each browser task, run `bash scripts/ensure_setup.sh` from this skill directory. If it fails, stop browser automation and report its message. The script checks for `ego-browser`; if missing, it downloads the official desktop installer into `~/Downloads` and exits with instructions for manual installation and GUI onboarding. The desktop app provides the CLI; there is no separate documented CLI package install.

After setup succeeds, run `ego-browser skill` before browser actions and follow the installed version's guide. This is the authoritative command reference for the installed client. If output is too large, redirect it to an OS temporary file and inspect only the relevant sections; remove that file when finished. Confirm commands with `ego-browser help` or the relevant documented guide before using any unfamiliar command or parameter.

For a first-time install where Chrome profile data has not yet been imported, pause and tell the user to complete the import or sign-in in the Ego Lite desktop window. Wait for confirmation before accessing authenticated pages. The downloaded installer is sourced from the official URLs documented in the Ego Lite repository. The helper inherits `HTTP_PROXY`/`HTTPS_PROXY` and applies curl connection and total timeouts.

## Isolate work in an Agent Space

Create or resume a dedicated task Space for the task. Keep its tabs and actions within that Space; do not take over or modify the user's personal Space unless the user asks. Reuse the task's existing page instead of spawning extra tabs, and finish or hand off the task according to the installed guide.

## Compact interaction reference

The standalone CLI is a launcher for the installed JS runtime, not a subcommand-per-action interface. Verified CLI entry points are:

| Purpose | Command |
|---|---|
| Read version-matched usage guide | `ego-browser skill` |
| Start one JS automation session | `ego-browser nodejs` |
| Run a short JS expression | `ego-browser nodejs -e '<JavaScript>'` |
| List CLI commands | `ego-browser help` |
| Upgrade an older client | `ego-browser upgrade` (only when the guide directs and the user approves) |

Run multi-step tasks in a single `ego-browser nodejs` session. The current documented JS API includes these forms:

```js
const task = await taskSpace("inspect the requested page");
const page = await task.newPage();
await page.goto("https://example.com");
console.log(await page.snapshot());       // compact current-viewport accessibility snapshot
await page.click("@21");                 // snapshot reference; selector forms are also supported
await page.fill("loc=css:input[name=q]", "search text");
const title = await page.evaluate(() => document.title);
console.log(title);
await task.finish();
```

Pass the script through a quoted heredoc in Bash/Git Bash:

```bash
ego-browser nodejs <<'EOF'
const task = await taskSpace("inspect the requested page");
const page = await task.newPage();
await page.goto("https://example.com");
console.log(await page.snapshot());
await task.finish();
EOF
```

Use `page.snapshot()` first; it returns a compact accessibility view for the current viewport. Use `page.snapshot({ scope: "full_page" })` only when off-screen nodes are necessary, or `page.snapshot({ scope: "subtree", root: "@12" })` for a specific subtree. Prefer snapshot refs (`@N`), accessible text, or a targeted `loc=css:` selector. Avoid frequent full-screen screenshots and raw full-page HTML dumps. Keep `page.evaluate()` bounded and return only the needed, JSON-serializable data.

The exact runtime guide from `ego-browser skill` takes precedence if APIs change. Do not invent standalone CLI flags such as `--space`, `--url`, or `--selector`; use the documented JS API within `ego-browser nodejs`.

## Human checkpoints

When a session expires, a CAPTCHA appears, SMS verification is requested, or a sensitive confirmation is required, stop immediately. Tell the user to handle it manually in the corresponding Agent Space window, wait for confirmation, then re-inspect the page before continuing. Do not retry in a loop or attempt to bypass verification.

## Resource pointer

Run [`scripts/ensure_setup.sh`](scripts/ensure_setup.sh) as the first step for every browser task; it checks CLI availability and, when missing, fetches the official platform installer with bounded network timeouts.
