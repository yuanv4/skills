---
name: feishu-cli
description: "Use when operating Feishu/Lark via lark-cli: messages/chats (IM), Docs/Markdown/Whiteboard, Wiki, Base (多维表格), Sheets, Slides, Calendar/Meeting minutes, Tasks, Approvals, Mail, Drive, Contacts, OKR, Attendance, Miaoda Apps, or Feishu URLs (/docx/, /wiki/, /base/, /sheets/, /minutes/). Do NOT use for generic web browsing (use ego-lite) or local Office files (use office-*)."
---

# Feishu / Lark CLI (lark-cli)

## Required setup and authoritative reference

Run `pwsh -NoProfile -File scripts/ensure_setup.ps1` from this skill directory as the first step of every Feishu task. If it exits non-zero, stop and report its message. The script checks that `lark-cli` is on `PATH`, a profile is initialized, and an active identity is available without printing any secrets.

`lark-cli` embeds version-matched domain skills inside the binary. Before calling an unfamiliar domain or command, read the matching embedded skill with `lark-cli skills read <skill>` (and its sub-files with `lark-cli skills read <skill> <relative-path>`, or discover all skills with `lark-cli skills list`). Confirm flags with `lark-cli <domain> --help` or `lark-cli schema <service>.<resource>.<method>`.

Prefer command styles in this order:
1. `+shortcut` (high-level task command, e.g. `lark-cli calendar +agenda`)
2. Typed API command (e.g. `lark-cli mail user_mailbox.messages list --user-mailbox-id me`)
3. Raw escape hatch (`lark-cli api <METHOD> <path> [--params <json>] [--data <json>]`)

Never invent flags or guess OpenAPI paths. When the user gives a Feishu/Lark link (or a `/wiki/` link on `doubao.com`), route by URL path pattern (`/docx/`, `/wiki/`, `/base/`, `/sheets/`, `/file/`, `/minutes/`) directly to `lark-cli` instead of fetching the web page.

## Identity and permissions

`--as user` acts as the logged-in user (personal calendar, Drive, docs, IM). `--as bot` acts as the app itself; querying user resources as bot returns empty success rather than an error. Verify the active identity from `ensure_setup.ps1` or `lark-cli whoami` before mutating or querying personal data.

If a call reports `missing_scopes`, auth errors, or a `console_url`, read:
`lark-cli skills read lark-shared references/lark-shared-identity-and-permissions.md`

## Compact CLI reference

| Purpose | Command |
|---|---|
| Check setup, profile, and identity | `pwsh -NoProfile -File scripts/ensure_setup.ps1` |
| Show effective identity (JSON) | `lark-cli whoami` |
| Diagnose local config and auth | `lark-cli doctor --offline` |
| List embedded domain skills | `lark-cli skills list` |
| Read embedded skill or reference | `lark-cli skills read <skill> [relative-path]` |
| Browse domain shortcuts and APIs | `lark-cli <domain> --help` |
| Inspect method params and scopes | `lark-cli schema <service>.<resource>.<method>` |
| Filter JSON or preview request | Append `--jq <expr>` or `--dry-run` |

### Domain to embedded skill map

| Task area | CLI domain | Embedded skill (`lark-cli skills read ...`) |
|---|---|---|
| Auth, identity, scopes, risk rules | `auth`, `config` | `lark-shared` |
| Messages, group chats, reactions | `im` | `lark-im` |
| Cloud docs, mindnotes, markdown | `docs`, `mindnotes`, `markdown` | `lark-doc`, `lark-markdown` |
| Wiki spaces and nodes | `wiki` | `lark-wiki` |
| Base / Bitable (多维表格) | `base` | `lark-base` |
| Spreadsheets, slides, whiteboards | `sheets`, `slides`, `whiteboard` | `lark-sheets`, `lark-slides`, `lark-whiteboard` |
| Drive files, uploads, permissions | `drive` | `lark-drive` |
| Calendar, events, meeting rooms | `calendar` | `lark-calendar` |
| Video meetings, minutes, notes | `vc`, `minutes`, `note` | `lark-meeting`, `lark-note` |
| Tasks, approvals, mail, contacts | `task`, `approval`, `mail`, `contact` | `lark-task`, `lark-approval`, `lark-mail`, `lark-contact` |
| OKR, attendance, Miaoda apps, events | `okr`, `attendance`, `apps`, `event` | `lark-okr`, `lark-attendance`, `lark-apps`, `lark-event` |
| Built-in workflows | - | `lark-workflow-meeting-summary`, `lark-workflow-standup-report` |

## Output contract and file paths

- **Success check**: Under default `--format json`, check `ok == true` (or exit code `0`). Do not check `code == 0`. Success envelopes omit top-level `code`, which appears only inside `error`.
- **Relative paths only**: Flags such as `--file`, `--output`, `--output-dir`, and `@file` accept only paths relative to the current working directory; absolute paths fail with `unsafe file path`. Prefer stdin for large JSON payloads.

## Safety and human checkpoints

- Never print `appSecret`, access tokens, or raw credential files to terminal output.
- Confirm user intent before write or delete actions, and preview with `--dry-run` when supported.
- **Exit code 10 (`high-risk-write` / `confirmation_required`)** is an approval gate, not an error. Stop, present `action`, `risk`, and key parameters to the user, wait for explicit approval, then rerun with the hinted confirmation flag (such as `--yes`) appended to the end of the original command. Never add `--yes` silently.
- **Auth and console URLs** (`verification_url`, `verification_uri_complete`, `console_url`): forward the URL verbatim (no encoding or edits) and generate a QR code via `lark-cli auth qrcode` (prefer PNG with `--output`; use `--ascii` only if asked). Present the URL first and the QR code second, then wait for user confirmation before retrying.

## Resource pointer

Run [`scripts/ensure_setup.ps1`](scripts/ensure_setup.ps1) as the first step of every Feishu task to verify `lark-cli` availability, profile configuration, and active identity.
