---
name: <legacy-controller>-ops
description: Use when operating the self-hosted <legacy-controller> Manager on the Synology NAS NAS or its Edge Agent on the <cloud-provider> cloud server — checking Manager/agent/environment health, inspecting containers, images, volumes, networks and Compose projects, reading logs, or making an approved change through <legacy-controller>-cli or the <legacy-controller> REST API.
---

# <legacy-controller> Ops

Control-plane layer above `nas-safe-compose-deploy`: that skill owns the Synology NAS
Compose boundary and the sudoers allowlist; this one owns <legacy-controller> itself. Compose
them — do not restate the NAS compose rules here.

## Topology (verified 2026-09-20)

| | Manager | Edge Agent |
|---|---|---|
| Container | `<legacy-controller>` (`ghcr.io/get<legacy-controller>app/manager`) | `<legacy-controller>-edge-agent` (`get<legacy-controller>app/agent`) |
| Host | Synology NAS+ (DSM 7.3.1) | <cloud-host> (Ubuntu 24.04) |
| Address | tailnet `http://<tailnet-ip>:3552` / LAN `http://<lan-ip>:3552` | tailnet `<tailnet-ip>` (`<relay-host>`, also the tailnet DERP relay) |
| Deploy root | `/volume/<pool>/docker/<legacy-controller>` | `~/<legacy-controller>-agent` |
| Docker access | `sudo -n /usr/local/bin/docker` (NOPASSWD allowlist only, no arbitrary root) | passwordless `sudo docker` |

Environments: `0` = NAS local Docker; `32f20a81-1504-4b36-af00-97b20101941d` =
`cloud-host` (edge, transport `websocket`).

The Manager is never exposed publicly — use the tailnet address. The cloud agent
opens an outbound tunnel and needs no inbound port.

## Credentials

Resolve the key at call time. **Never write a key into this file, into a command
whose output is shown, or into a log.**

| Tier | Location | Use |
|---|---|---|
| admin (default) | `api_key:` in `~/.config/<legacy-controller>cli.yml` (0600) — also the fallback for `scripts/<legacy-controller>-api.sh` | everything, including `--env 0` and mutations |
| restricted (agent-scoped) | `~/.config/<legacy-controller>/agent.key` (0600) | opt-in for read-only work: `<LEGACY_CONTROLLER>_API_KEY_FILE=~/.config/<legacy-controller>/agent.key scripts/<legacy-controller>-api.sh …` |

The restricted key only reaches its own environment (`cloud-host`): `--env 0`,
`environments test` and mutations return 403.

**Because the default key is admin, the approval rules below — not key scope —
are the guard on destructive actions.**

Resolution order: `<LEGACY_CONTROLLER>_API_KEY` → `<LEGACY_CONTROLLER>_API_KEY_FILE` → `api_key:` in
`~/.config/<legacy-controller>cli.yml`. The CLI reads no key from the environment, so a
per-call override needs a separate config file via `-c`.

Auth quirks (verified): REST uses `X-API-Key: <key>` —
`Authorization: Bearer <key>` returns 401.

## Two drivers

1. **`<legacy-controller>-cli`** (v2.13.0+) — `--json` / `--output json` everywhere,
   `--env <id>` per invocation, `-c <path>` to pin a config file.
2. **REST API** — the contract of record, via `scripts/<legacy-controller>-api.sh`. The CLI is
   officially "very new and may be buggy"; never depend on it alone.

Setup (config is created 0600):

```sh
<legacy-controller>-cli -c ~/.config/<legacy-controller>cli.yml config set \
  server-url http://<tailnet-ip>:3552 api-key "$<LEGACY_CONTROLLER>_API_KEY"
```

If a CLI call hangs, unset `HTTP_PROXY`/`HTTPS_PROXY` — tailnet traffic must go direct.

## Verified surface

| Call | Result |
|---|---|
| `<legacy-controller>-cli doctor` | config / auth / connection table |
| `<legacy-controller>-cli --json environments list` | all environments |
| `<legacy-controller>-cli --env <cloud-id> --json containers list` | cloud containers |
| `<legacy-controller>-cli --env <cloud-id> --json containers get <id>` | object at top level — **no** `success`/`data` envelope |
| `scripts/<legacy-controller>-api.sh GET /api/health` | 200 while the Manager is up |
| `scripts/<legacy-controller>-api.sh GET /api/environments/<id>/containers` | same data as the CLI |
| `<legacy-controller>-cli --env 0 --json containers list` | NAS local containers (admin key; 403 with the restricted key) |
| `scripts/<legacy-controller>-api.sh GET /api/auth/me` | confirms which user/permissions the key carries |

With the restricted agent key: `--env 0`, `environments test` and mutations fail
with 403 `permission denied`.

Known gaps, do not rediscover them:

- The CLI has **no `logs` subcommand** — only `--log-json`/`--log-level`.
- `GET /api/environments/<id>/containers/<id>/logs/download` returns
  **502 `failed to proxy request through tunnel`** for edge environments.

⇒ Read logs where they live:

```sh
ssh <nas-ssh-alias> 'sudo -n /usr/local/bin/docker logs --tail 100 <legacy-controller>'
ssh <user>@<cloud-host> 'sudo docker logs --tail 100 <legacy-controller>-edge-agent'
```

## Healthy looks like

- `scripts/<legacy-controller>-api.sh GET /api/health` → 200.
- `environments list`: `cloud-host` `status=online` with
  `edgeTransport`/`lastEdgeTransport=websocket`.
- The agent container is `Up` both in `containers list --env <cloud-id>` and on
  the cloud host.

## Changes

Before any mutation, state host, environment id, target and the exact command;
get explicit approval; then run only that. Never bundle a mutation with a read.

Destructive or wide-blast-radius actions (`delete`, `prune`, `down`, `redeploy`,
volume/image removal, Compose edits) additionally require listing the affected
objects first and keeping prior state until verification passes.

## Pitfalls

- ghcr.io's blob CDN is unreachable from the <cloud-provider> host (manifests resolve,
  layers hang): pull the Docker Hub image name (`get<legacy-controller>app/agent`) or retag a
  `ghcr.nju.edu.cn` pull. The UI's "upgrade agent" may retry ghcr and hang.
- The Manager's `ENCRYPTION_KEY` must never change.
- <legacy-controller> password policy is ≥12 chars with upper + lower + digit + symbol; the UI
  can silently swallow this validation error.
- A connection failure is usually Tailscale or an ACL, not <legacy-controller>.
