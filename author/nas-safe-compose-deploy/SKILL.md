---
name: nas-safe-compose-deploy
description: Use for safe Docker Compose deployment, restart, troubleshooting, health checks, or rollback on the Synology NAS Synology NAS.
---

# Synology NAS Safe Compose Deploy

- Host: `<nas-ssh-alias>`; deployment root: `/volume/<pool>/docker`.
- Use Compose only; never use ad-hoc `docker run`.
- Read `~/.ssh/config` and connect with `ssh <nas-ssh-alias>`. Never expose keys or request a sudo password.

## Controlled access

Docker is available only through a sudoers allowlist. Direct Docker socket access and unrelated `sudo` commands may fail by design. Never weaken that boundary.

On the NAS, choose the allowed Compose command:

```sh
if sudo -n /usr/local/bin/docker compose version >/dev/null 2>&1; then
  compose() { sudo -n /usr/local/bin/docker compose "$@"; }
else
  compose() { sudo -n /var/packages/ContainerManager/target/usr/bin/docker-compose "$@"; }
fi
```

Use `compose -f "<COMPOSE_FILE>" …` from `"<PROJECT_ROOT>"`. If a project provides a protected deployment identity, use its reference with `BatchMode=yes` and `IdentitiesOnly=yes`; never print or copy the key.

## Workflow

1. Read-only preflight: transport, `df -h /volume/<pool>/docker`, `compose config --quiet`, `compose ps`, and relevant logs.
2. Before mutation, obtain explicit approval naming the Synology NAS host, project, service, and exact command.
3. Run only the approved `pull`, `build`, `up -d`, `up -d --force-recreate <SERVICE>`, or restart command. Do not add `--build`, cleanup, or unrelated services unless approved.
4. Verify `compose ps`, a bounded local health check, exported behavior, and logs without exposing secrets.

## Rollback

Keep the prior image, Compose state, and persistent data until verification passes. If deployment fails, stop and obtain separate approval before restoring the known-good state with `up -d`. Never delete failure evidence first.
