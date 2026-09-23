---
name: <legacy-tool>-ops
description: Use when operating or changing the single-host <legacy-tool> on the <cloud-provider> cloud server cloud-host (<cloud-host> / tailnet <tailnet-ip>) that manages all workload stacks, or when a <legacy-tool> "update available" check appears to do nothing. Covers health checks, compose/stack changes, deploys, update policy, logs, and the Core/Periphery/Mongo trio itself.
---

# <legacy-tool> Ops (cloud-host single host)

<legacy-tool> Core + Periphery + MongoDB on one host, adopted all six pre-existing
compose projects from the decommissioned <legacy-controller> setup. Verified 2026-09-23.

Boundary: this skill owns **<legacy-tool> on cloud-host**. The NAS compose boundary
belongs to `nas-safe-compose-deploy` — do not apply NAS compose rules here.

## Topology (verified)

| | Value |
|---|---|
| Host | `<cloud-host>` (<cloud-provider> Cloud), tailnet `<tailnet-ip>` |
| UI / API | `http://<tailnet-ip>:9120` — **tailnet only** |
| Containers | `<controller>-core`, `<legacy-tool>-periphery-1`, `<controller>-mongo` (compose project `<legacy-tool>`) |
| Memory | mongo ~297 MiB + core ~78 MiB + periphery ~77 MiB ≈ **452 MiB** |
| Deploy root | `/home/<user>/<legacy-tool>-deploy` (compose.env, mongo.compose.yaml, scripts/, backups/) |
| Stacks root | `/home/<user>/<legacy-tool>/stacks/<name>/compose.yaml` (`PERIPHERY_ROOT_DIRECTORY=/home/<user>/<legacy-tool>`) |
| Registry egress | via the desktop proxy `http://<tailnet-ip>:7891` (see Auto-update) |
| Admin | user `admin`; password in `/home/<user>/<legacy-tool>-deploy/INITIAL_ADMIN_PASSWORD.txt` (0600) |
| Compose CLI | host has Docker Compose v5.5.1 |

`PERIPHERY_ROOT_DIRECTORY` is mounted at the **same path inside and outside**
the container — required, otherwise Periphery cannot locate stack files.

## Access

- **ssh**: always `ssh -F ~/.ssh/config <cloud-host>`. The system ssh config
  on this desktop is unreadable by ssh (`/etc/ssh/ssh_config.d/20-systemd-ssh-proxy.conf`
  is owned by `nobody:nogroup`), so plain `ssh <host>` fails with
  "Bad owner or permissions".
- **UI**: `http://<tailnet-ip>:9120`. Never expose publicly — `<reverse-proxy>`
  (`*:8443`) and `<tunnel>` (`*:20241`) are host-network and own the public
  entry points. Keep Core bound to the tailnet IP.
- **API helper**: `scripts/<legacy-tool>-api.sh` (see below). It resolves the admin
  password over ssh, caches the JWT (Core rate-limits logins to 5 per 15 s) and
  keeps secrets out of argv.

## API map (verified against the running instance)

There is **no `/api` prefix**. Routes are grouped `/read`, `/write`, `/execute`:

```sh
# login -> {"type":"Jwt","data":{"jwt":"..."}}; use header  Authorization: Bearer <jwt>
POST /auth/login/LoginLocalUser   {"username":"admin","password":"..."}
```

| Need | Route | Group |
|---|---|---|
| servers | `ListServers` | read |
| stacks + state/services/update flags | `ListStacks` | read |
| stack config (auto_update, environment, run_directory) | `ListFullStacks` | read |
| containers / container logs | `ListContainers`, `GetContainerLog` (`{server,container,tail}`) | read |
| stack logs | `GetStackLog` (`{stack,services:[names],tail}` — **`services` is required**) | read |
| deploy operation + per-stage command output | `GetUpdate` (`{id:"<hex>"}` — a **string**; `{"$oid":…}` is rejected) | read |
| update history | `ListUpdates` (no args: `'{}'`) | read |
| create / update / rename stack | `CreateStack`, `UpdateStack`, `RenameStack` | **write** |
| update detection | `CheckStackForUpdate` | **write** (not execute) |
| deploy | `DeployStack`, `DeployStackIfChanged` | execute |
| restart / stop / start stack | `RestartStack`, `StopStack`, `StartStack` | execute |
| prune / cleanup | `PruneImages`, `PruneSystem`, … | execute |

Gotchas that cost time if forgotten:

- `CheckStackForUpdate` is under **`/write`**, not `/execute` (passing the wrong
  group returns `unknown variant ... expected one of ...`).
- Id field shapes differ: `ListServers`/`ListStacks` → `.id` (string);
  `ListFullStacks` → `._id` = `{"$oid": "..."}`.
- `ListStacks` carries `info.state` + `info.services`; `ListFullStacks` carries
  `config.*` + `info.latest_services`. **Join on name** — neither has everything.
- `info.services` is an array of **objects**
  (`{service,image,latest_image,update_available}`), not strings.
- The OpenAPI spec is served at `GET /docs` as HTML with the full spec inline in
  `<script id="api-reference" type="application/json">`. There is no
  `/api/docs`, `/openapi.json` or `/api/openapi.json`.
- Core binds **only** the tailnet address, so `http://127.0.0.1:9120/docs` is
  refused **on the host itself** — use `http://<tailnet-ip>:9120/docs`.

## Helper

```sh
cd <this skill dir>
./scripts/<legacy-tool>-api.sh servers          # server connection state
./scripts/<legacy-tool>-api.sh stacks           # name, state, services, auto_update, run_dir
./scripts/<legacy-tool>-api.sh health           # servers + stacks + running container count
./scripts/<legacy-tool>-api.sh containers
./scripts/<legacy-tool>-api.sh check <stack>    # update detection (read the Core log too!)
./scripts/<legacy-tool>-api.sh deploy <stack>
./scripts/<legacy-tool>-api.sh logs <stack> [tail]
./scripts/<legacy-tool>-api.sh clogs <container> [tail]
./scripts/<legacy-tool>-api.sh call <read|write|execute> <Operation> '<json>'
```

## Stack model (how these stacks are configured)

- `files_on_host: true`, `run_directory: /home/<user>/<legacy-tool>/stacks/<name>`,
  `file_paths: ["compose.yaml"]` → the compose file on the host is what runs.
- `environment` (Stack config field) is written to `<run_dir>/.env` and passed via
  `--env-file`. That field is the **source of truth**; <legacy-tool> appends a trailing
  newline. The generated `.env` is root-owned — editing it by hand is pointless,
  the next deploy overwrites it. It also **only exists after a deploy**, so
  validation like `docker compose -f compose.yaml config --no-interpolate -q`
  needs `sudo` (and fails outright on the missing file before the first deploy).
- **Adoption rule**: <legacy-tool> matches a stack to an existing compose project by
  name. Stack name must equal the compose project name, or set `project_name`.
  All six here match by name.
- Verified: adopting an already-running project and then deploying is a **no-op**
  — `docker compose up -d` with an identical resolved config leaves container ID
  and `StartedAt` unchanged. Re-confirmed on `<service>` after the proxy change.

## Auto-update: fixed end to end (2026-09-23)

**Status: both halves work.** Detection was repaired by routing Periphery through
the desktop proxy (Part 1); applying was repaired by removing
`pull_policy: never` from the 5 registry-backed stacks (Part 2). Verified: all 5
stacks report real digests matching the running containers **byte-for-byte**, and
`DeployStack` now logs `Image … Pulling` → `Pulled` where it logged `Skipped`.

These were **two independent failure modes**, so fixing one is not enough — a
proxy-only fix leaves a system that notices updates and then does nothing about
them, and a `pull_policy`-only fix leaves detection silently failing. Do not
"simplify" either half away.

### Why it was broken (keep this — it is the whole reason for the config)

1. Periphery resolves remote digests with
   `docker buildx imagetools inspect --format "{{json .Manifest}}" <image>`
   (`bin/periphery/src/docker/image.rs:192`, `get_image_digest_from_registry`).
2. That CLI path **ignores `daemon.json` `registry-mirrors`** — it talks straight
   to `registry-1.docker.io`.
3. On this host `registry-1.docker.io` / `auth.docker.io` / `index.docker.io`
   resolve into Meta IPv6 space (`2a03:2880::/32`, DNS poisoning) and are
   unreachable, so every attempt burns the full TCP timeout (~30 s).
4. The timeout is **hardcoded to 10 s at that call site**
   (`CommandOptions::default().timeout(Duration::from_secs(10))`) and is not
   configurable — upstream removed the periphery `custom_timeout` option
   (open issues #1353 / #810 / #1278). 30 s > 10 s ⇒ every check failed.

Measured on this host, before → after:

| | direct (broken) | via proxy (fixed) |
|---|---|---|
| `registry-1.docker.io/v2/` | `000`, timeout | `401` / 0.63 s |
| `auth.docker.io/token` | `000`, timeout | `200` / 0.36 s |
| `docker buildx imagetools inspect` (host) | 30.1 s **fail** | 3.65 s ok |
| same, **inside the Periphery container** | 30.1 s **fail** | **3.46 s ok** |
| <cloud-provider> mirror manifest (control) | 0.89 s, no token needed | 0.89 s |
| local `RepoDigests` inspect (control) | 0.065 s | 0.065 s |

The command only had to get under the 10 s hard timeout — 3.5 s clears it.

**Headroom is real but not huge.** Five consecutive runs of the exact command
inside the Periphery container measured **3.4 / 3.4 / 3.4 / 3.9 / 4.5 s**. That is
~2x margin. If the desktop proxy degrades or `yuanv4-wujie14xa` reroutes, checks
start failing intermittently long before they fail completely — treat a rising
check duration as the early warning.

### Part 1 — detection: proxy for Periphery (done)

`periphery` in `/home/<user>/<legacy-tool>-deploy/mongo.compose.yaml` carries
`HTTP_PROXY` / `HTTPS_PROXY` (upper and lower case) pointing at
`http://<tailnet-ip>:7891`, the mixed proxy on desktop node
`yuanv4-wujie14xa` (tailnet). **Only `periphery` needs it**: Core delegates all
registry work to Periphery, and stack deploys reach registries through the Docker
*daemon*, not the container's network. Pre-change file is backed up as
`/home/<user>/<legacy-tool>-deploy/backups/mongo.compose.yaml.bak-<ts>`.

**`NO_PROXY` is load-bearing — never drop these entries:**

```
NO_PROXY=localhost,127.0.0.1,core,mongo,<controller>-core,<controller>-mongo,<tailnet-ip>,<registry-mirror>,<link-local-ip>
```

- **`core` is a hard requirement.** `PERIPHERY_CORE_ADDRESS=ws://core:9120` and
  <legacy-tool>'s HTTP client (reqwest) picks up proxy env vars automatically, so
  without `core` the WebSocket link is routed into the proxy and **the control
  plane breaks**. Verify after any change here — the periphery log must contain
  `Logged in to <legacy-tool> Core core:9120 websocket as Server cloud-host`:
  `ssh -F ~/.ssh/config <cloud-host> 'sudo docker logs --tail 20 <legacy-tool>-periphery-1'`
- `<registry-mirror>` / `<link-local-ip>` are internal addresses the proxy
  cannot reach — keep them direct.

Apply / change it with (periphery only, ~3 s, workloads untouched):

```sh
cd /home/<user>/<legacy-tool>-deploy
sudo docker compose -p <legacy-tool> -f mongo.compose.yaml --env-file compose.env up -d periphery
```

### Dependency warning

Detection now requires **the desktop (`yuanv4-wujie14xa`) and its proxy to be
online**. If it goes down, checks quietly return to failing — nothing already
running is affected and no wrong deploy happens, you just stop being told about
updates. The symptom is this WARN reappearing:

```
WARN CheckStackForUpdate ... Failed to check for update | Stack: <service> | Service: <service>
  Error: Decoded error message over Core-Periphery communication channel:
         Command timed out after 10.0s (process group killed)
```

Moving the egress to another node is a one-line proxy URL change + periphery
redeploy.

### The API will not tell you it failed — verify with two signals

`CheckStackForUpdate` has **no error field**: a timeout returns
`update_available=false`, indistinguishable from "up to date". Never accept
`check` output alone.

```sh
# 1) negative signal — timeouts in the Core log; expect 0 after a good check.
#    Pass the timestamp with an explicit Z: this host is UTC+8 while container
#    logs are UTC, and `docker logs` reads a bare RFC3339 timestamp as local time.
ssh -F ~/.ssh/config <cloud-host> \
  'sudo docker logs --since 30m <controller>-core 2>&1 | grep -c "Command timed out"'

# 2) positive signal — the field the check actually writes.
./scripts/<legacy-tool>-api.sh call read ListFullStacks '{}' > /tmp/full.json
python3 -c '
import json
d=json.load(open("/tmp/full.json"))
if isinstance(d,dict): d=d.get("data",d)
for s in sorted(d, key=lambda x: x.get("name","")):
    for sv in (s.get("info") or {}).get("latest_services") or []:
        print("%-24s %-20s" % (sv.get("service_name"), sv.get("image_digest")))'
```

`info.latest_services[].image_digest` is the landing site of the check: a real
`<image>@sha256:…` proves the registry round trip succeeded; `None` means that
service failed. Verified 2026-09-23 after the fix — the five registry-backed
stacks all carry digests, `<reverse-proxy>` carries `None`, which is exactly the expected
success/failure split (<reverse-proxy>'s failure is the control group).

Two traps that make this evidence lie if you read it carelessly:

- **Anchoring the log window.** `--since 30m` reaches back across a change and
  silently includes pre-fix failures, which reads exactly like a fresh
  regression. Anchor the window to a known timestamp
  (`--since 2026-09-23T02:05:40Z`) or use a narrow one. Also remember container
  logs are UTC while the host is UTC+8.
- **Reading digests too soon after a deploy.** `DeployStack` refreshes the stack
  cache and resets `image_digest` to `None`; the value only comes back on the
  next check. Seeing `None` right after a deploy is **not** a detection failure.
  Re-run `./scripts/<legacy-tool>-api.sh check <stack>` first, then judge.

**Do not use `ListStacks` → `info.services[].latest_image` as evidence: it is
null for every stack, success or failure.**

### Part 2 — applying: `pull_policy: never` removed (fixed 2026-09-23)

Detection is not updating. This was the second, independent failure: **nothing was
ever fetched**, because all six stacks declared `pull_policy: never`.

**Done:** removed from `<service>`, `cliproxyapi`, `<tunnel>`,
`<service>`, `<service>`. **Kept on `<reverse-proxy>`** — it has no upstream
repo, so a pull there would fail and, per the abort rule below, break every <reverse-proxy>
deploy. Backups: `/home/<user>/<legacy-tool>-deploy/backups/stacks-<ts>/*.compose.yaml`.

What <legacy-tool> actually runs (source-verified against `main`,
`bin/periphery/src/api/compose.rs`):

| Step | Command | Timeout |
|---|---|---|
| `auto_pull` (only when `config.auto_pull`) | `docker compose -p X -f Y --env-file Z pull` | none |
| deploy | `docker compose -p X -f Y --env-file Z up -d` | none |

Line 673 is explicit: *"Pull images before destroying to minimize downtime. **If
this fails, do not continue.**"* — a failing pull **aborts the whole deploy**. That
is exactly why `never` felt safe: it can never fail. It can also never update.

The 10 s limit is **not** a global default: `CommandOptions::default()` leaves
`timeout: None` (`lib/command/src/options.rs`); it is set per call site, and only
the digest check sets it (`bin/periphery/src/docker/image.rs:201`). A slow 60 s
pull is **not** killed — which is what makes removing `never` viable at all.

Measured three-way control on cloud-host (`docker compose pull`, image present):

| compose file | result |
|---|---|
| no `pull_policy` | `Image X: Pulling` → `Pulled` ✅ |
| `pull_policy: missing` | `Image X: Pulling` → `Pulled` ✅ |
| `pull_policy: never` | **`Image X: Skipped`** ❌ |

`up -d --pull always` *does* override `pull_policy: never` — the CLI flag wins.
<legacy-tool> does not use that flag, it issues a separate `pull`, and **that** honours
the key. Testing with the flag will tell you the opposite of the truth.

Why `never` is there: the stacks carry the author's note on `cliproxyapi` —
*"只有<cloud-provider>内网 registry mirror 可用，故 tag 固定并用 pull_policy:never"* — a pre-<legacy-tool>
workaround for the host's broken registry egress. It bought unbreakable deploys at
the price of never fetching anything.

Current registry reachability (measured on the host):

| Host | DNS | TCP 443 |
|---|---|---|
| `<registry-mirror>` | `<link-local-ip>` (internal) | ok 0.01 s ✅ |
| `docker.cnb.cool` | `<link-local-ip>` (internal) | ok 0.01 s ✅ |
| `registry-1.docker.io` | `<observed-ip>` (poisoned) | **FAIL 8 s** ❌ |

Hub images get through **via the mirror** (a `hello-world` daemon pull succeeded in
62 s — slow, but not killed), `docker.cnb.cool` is reachable directly, and
`registry-1.docker.io` is not.

Rules if you remove it:

- **Per stack, and keep it on `<reverse-proxy>`** — that image has no upstream repo, so a
  pull would fail and abort every <reverse-proxy> deploy.
- Verify pullability **before** removing, or you convert a stack that deploys fine
  today into one that cannot deploy at all.
- `pull_policy` lives in the **on-host** compose file, which is authoritative
  (`files_on_host: True`, `file_contents` empty) — edit
  `/home/<user>/<legacy-tool>/stacks/<name>/compose.yaml`, not the <legacy-tool> UI.

List current policy across all stacks — **anchor the pattern to the key**, the
comments above also contain the word `pull_policy`:

```sh
ssh -F ~/.ssh/config <cloud-host> \
  'for d in /home/<user>/<legacy-tool>/stacks/*/; do echo "$(basename $d): $(sudo grep -hE "^[[:space:]]*pull_policy" $d/compose.yaml | tr -d " ")"; done'
```

Only `<reverse-proxy>: pull_policy:never` should appear; every other stack prints nothing.

Real update test after the change: push a new tag, wait for `poll_for_updates`,
then confirm the running image ID changed.

#### Post-change verification (reproduce this, and steal the technique)

<legacy-tool>'s operation record contains the **actual command output per stage** — the
only honest evidence that a pull really happened:

```sh
./scripts/<legacy-tool>-api.sh call read GetUpdate '{"id":"<hex operation id>"}'
```

The `DeployStack` response hands you `_id.$oid`; poll `GetUpdate` until `status`
is `Complete`, then read `logs[]`. Stages are `Write Environment File`,
`Compose Config`, `Compose Pull`, `Compose Up` — **`Compose Pull` is where
`pull_policy` shows up**. Poll this after every deploy.

To find a recent operation instead of capturing one: `ListUpdates '{}'` returns
`{"updates":[{id,operation,status,target}]}` where `id` is a **plain 24-char
string**, so it feeds straight into `GetUpdate`.

Before (with `never`) vs after, verbatim from that record on `<service>`:

```
before: cmd=docker compose -p <service> -f compose.yaml --env-file .env pull
        stderr=' Image xream/<service>:2.39.9 Skipped '
after : stderr=' Image xream/<service>:2.39.9 Pulling \n Image xream/<service>:2.39.9 Pulled '
```

All five verified the same way; containers stayed untouched (identical ID /
`StartedAt` / `RestartCount`) because every digest already matched:

| stack | deploy | `Compose Pull` | container |
|---|---|---|---|
| `<service>` | 36 s | Pulling → **Pulled** | unchanged |
| `<service>` | 67 s | Pulling → **Pulled** | unchanged |
| `<tunnel>` | 6 s | Pulling → **Pulled** | unchanged |
| `<service>` | 6 s | Pulling → **Pulled** | unchanged |
| `cliproxyapi` | 67 s | Pulling → **Pulled** | unchanged |

The 67 s entries are the poisoned-DNS stall (~60 s) on the Hub path — exactly the
delay the old `never` policy was hiding. They did **not** time out, which is the
observable proof that the pull path carries no 10 s limit.

Read-only pre-check, run before changing anything (no pull, no state change):
`<registry-mirror>/v2/<repo>/manifests/<tag>` returns **200** with a
`Docker-Content-Digest` equal to the running image's `RepoDigest` for all four Hub
images; `docker.cnb.cool` returns 401 with
`WWW-Authenticate: Bearer realm="https://docker.cnb.cool/service/token"`, then
token (0.03 s) → manifest 200. **A 401 from a registry is normal auth, not
unreachability.**

### <reverse-proxy> always fails, by design

`<reverse-proxy>-cloudflare:2.11.4` is a local build with no upstream repo, so the registry
answers `pull access denied, repository does not exist or may require
authorization`. Its `auto_pull` / `auto_update` / `poll_for_updates` are all off,
so the scheduled poll never touches it — but **manual** checks evaluate every
service (the manual path deliberately ignores `auto_update_skip_services`) and
will log exactly one WARN for <reverse-proxy>. **That warning is expected, not a
regression** — do not "fix" it and do not hook <reverse-proxy> into auto-update. Its real
replacement path is a <legacy-tool> Build resource from `/home/<user>/<reverse-proxy>/Dockerfile`.

### <service>: updates come from Docker Hub (corrected)

An earlier draft of this skill called this stack a local-build footgun. **That was
wrong** — the image is built elsewhere and pushed to `yuanv4/<service>`; the
host only pulls. Verified: the running container's image ID, that image's
`RepoDigests`, and the digest <legacy-tool> resolves from the Hub are all the *same*
value (`sha256:376f13cf…`), i.e. what runs is bit-for-bit the published image, and
there is no build context on the host (`/home/<user>/<service>` is only the
bind-mounted data dir).

Its only real problem was `pull_policy: never` (previous section) — now removed,
so this stack updates itself from the Hub. Push a new tag and it gets picked up.

### Context: why <legacy-controller> detected updates and <legacy-tool> did not

<legacy-controller>'s Manager ran on the NAS, where registry egress is good; <legacy-tool> resolves
digests on the workload host. Detection quality follows the control plane's
network, not the tool — which is why the fix is an egress path for the workload
host rather than a <legacy-tool> setting.

## Schedules (daily, enabled)

| 01:00 | `Backup Core Database` → `/home/<user>/<legacy-tool>-deploy/backups/` |
| 03:00 | `Global Auto Update` — genuinely effective now (detection **and** pull both verified 2026-09-23) |
| 06:00 | `Rotate Server Keys` |

`<LEGACY_TOOL>_RESOURCE_POLL_INTERVAL=15-min`, `<LEGACY_TOOL>_MONITORING_INTERVAL=15-sec`.

## Managing <legacy-tool> itself

```sh
ssh -F ~/.ssh/config <cloud-host>
cd /home/<user>/<legacy-tool>-deploy
sudo docker compose -p <legacy-tool> -f mongo.compose.yaml --env-file compose.env up -d
sudo docker compose -p <legacy-tool> -f mongo.compose.yaml --env-file compose.env logs --tail 50 core
sudo docker logs --tail 100 <legacy-tool>-periphery-1
```

Config lives in `/home/<user>/<legacy-tool>-deploy/compose.env` (0600). Never change
`<LEGACY_TOOL>_JWT_SECRET`, `<LEGACY_TOOL>_DATABASE_PASSWORD`, `<LEGACY_TOOL>_PERIPHERY_PUBLIC_KEY` or
`<LEGACY_TOOL>_HOST` casually — sessions/database auth/Periphery handshake depend on them.
Ports: `<tailnet-ip>:9120:9120` only.

## Images in play (verified against registries)

| Image | Source | Auto-update |
|---|---|---|
| `<reverse-proxy>-cloudflare:2.11.4` | **no upstream** — built from `/home/<user>/<reverse-proxy>/Dockerfile` | must stay `auto_pull=false`, else deploys fail |
| `yuanv4/<service>:latest` | Docker Hub (built and pushed elsewhere; the host only pulls) | auto-update **on**, digest matches |
| `xream/<service>`, `eceasy/cli-proxy-api`, `cloudflare/<tunnel>`, `docker.cnb.cool/haierkeys/<service>` | registries | pullable |

## Pitfalls

- **ghcr.io blob CDN is unreachable from this host** (manifests resolve, layers
  hang). The <legacy-tool> images come from Docker Hub `moghtech/<legacy-tool>-core:2` and
  `moghtech/<legacy-tool>-periphery:2` — verified **byte-identical image IDs** to the
  ghcr images. Do not switch the compose back to `ghcr.io`.
- **Daemon-side pulls are slow** (~60 s for a brand-new tiny image): the daemon
  still stalls on the poisoned Hub endpoints before falling back to the fast
  <cloud-provider> mirror (0.89 s). Deploys do **not** time out (the deploy command has no
  timeout; only the digest check has the hardcoded 10 s), so this is a speed
  issue only. Optional fix: give `docker.service` the same proxy, or `/etc/hosts`
  blackhole the three Hub hostnames so the daemon fails fast into the mirror.
  Note that blackholing does **not** fix buildx-based detection.
- MongoDB `--wiredTigerCacheSizeGB` has a **0.25 GB floor**, so the trio cannot
  drop below roughly 450 MiB. FerretDB is the only way to reclaim ~200 MiB.
- Compose v5.5.1 + <legacy-tool>: memory limits inside stacks are ignored (upstream #1128).
- The `<legacy-tool>` compose project is deployed **outside** <legacy-tool>; its images carry
  `<legacy-tool>.skip` so <legacy-tool>'s own maintenance procedures do not stop it.
- A failed update check leaves `update_available=false`, **not** an error — never
  treat a clean `check` output as proof that detection works.
- **`pull_policy: never` silently disables auto-update**, and "for safety" is an
  easy way to reintroduce it. Every other stack now issues a real registry pull on
  every deploy — keep `<reverse-proxy>` as the sole exception. A local-only image *does*
  warrant `never`, but then that stack cannot auto-update by construction.
- Detection alone proves nothing: `check` + a real `Pulled` in the `GetUpdate`
  record are two different signals and you need both.

## Changes

State host, target and the exact command; get explicit approval; run only that;
verify; never bundle a mutation with a read. For destructive actions
(`DestroyStack`, `Prune*`, volume/image removal) also list the affected objects
first and keep prior state until verification passes.

Repairs applied 2026-09-23, in order (both verified end to end, evidence above):

1. `periphery` proxy env in `mongo.compose.yaml` → fixes **detection**.
   Backup: `backups/mongo.compose.yaml.bak-<ts>`.
2. `pull_policy: never` removed from 5 stacks' `compose.yaml` → fixes **applying**.
   Backup: `backups/stacks-<ts>/*.compose.yaml`.

## Decommissioned <legacy-controller> (context, do not revive)

**<legacy-controller> is fully gone as of 2026-09-23** — this is the point of no return; there
is nothing left to roll back to.

- **NAS**: `docker ps -a` is **empty** (no containers at all) and `/volume/<pool>/docker`
  holds only `@eaDir`. `/volume/<pool>/docker/<legacy-controller>` is deleted; no <legacy-controller> images or
  volumes remain.
- **cloud-host**: the edge agent, its image, volume and `/home/<user>/<legacy-controller>-agent`
  were deleted, and `/home/<user>/<legacy-controller>-projects-backup` (pre-migration compose
  files + plaintext `.env`) was removed after all six stacks were verified under
  <legacy-tool>. `/home/<user>` now holds only the six data dirs plus `<legacy-tool>/` and
  `<legacy-tool>-deploy/`.
- **Desktop**: `~/.config/<legacy-controller>cli.yml`, `~/.config/<legacy-controller>/`, the `<legacy-controller>-cli`
  binary (`~/.local/bin/` and a workspace copy), its tarball, the CLI config at
  `Projects/workspace/work/<legacy-controller>cli.yml`, `<legacy-controller>-openapi.json`, the
  `<legacy-controller>-migration`/`<legacy-controller>-deploy` project dirs and the `<legacy-controller>-ops` skill were
  all removed; a home-wide `find -iname '*<legacy-controller>*'` now returns nothing. The
  `skills` repo deletion is committed (`chore: 退役 <legacy-controller>-ops 并新增 <legacy-tool>-ops
  技能`, not yet pushed).

Consequences worth knowing:

- The archived `<legacy-tool>-deploy/scripts/<legacy-tool>-migrate-stacks.sh` still points at
  `/home/<user>/<legacy-controller>-projects-backup`, so it **can no longer be re-run as-is**.
  The <legacy-tool> stack config in Mongo plus `/home/<user>/<legacy-tool>/stacks/` are now the
  only source of truth for these stacks.
- The NAS sudoers entry is `(root) NOPASSWD:` for the docker binaries only (plain
  `(ALL) ALL` still needs a password), so **deleting host paths on the NAS needs a
  real terminal** — the passwordless path is `sudo -n /usr/local/bin/docker …`.
- <legacy-controller>'s plaintext `AGENT_TOKEN` is live nowhere: the agent is deleted, the
  Manager and its data are gone, and the desktop copies that documented it are
  removed. (The old inventory file only ever described the variable; it did not
  contain the value, so no rotation is implied by its deletion. The `api_key` in
  the deleted `<legacy-controller>cli.yml` became useless with the Manager's data.)
