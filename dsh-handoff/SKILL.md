---
name: dsh-handoff
description: "Use /dsh-handoff to write a handoff document and start a new DSH session in the source session's workspace. Supports document-only requests. Discussing or editing this skill does not start a handoff."
argument-hint: "What should the next session do?"
disable-model-invocation: true
---

# DSH handoff

Locate the installed `handoff` skill by name through skill discovery, read its instruction file directly, and follow its document-writing rules. Use the current unfinished work when no task is supplied. Editing this skill does not start a handoff.

Apply these DSH additions:

1. Save the document in a unique OS temporary subdirectory and keep it available for the next session. Include the working directory or worktree, scope, pending decisions, and permission constraints. Read it back. For a document-only request, return its link and stop.
2. Load `dsh-doc` and read the installed session and workspace contracts. Use a native ordinary-session creation tool when available. For the current runtime host's API Gateway, read [authentication.md](references/authentication.md) and use `withGateway` from [gateway.mjs](scripts/gateway.mjs) for all calls. It exchanges the current launch token for an API Cookie and keeps credentials in memory. `DSH_WEB_URL` alone supplies no authentication; loopback requests also require a Cookie. Keep the current session active; other processes, scheduled tasks, and subagents are not substitutes for a new session in that host.
3. Resolve the invoking session's registered workspace. Override it only for a user-requested destination that resolves to an existing registered workspace. Create with the verified `workspaceId`, omitting `cwd`, and preserve the current `agentPreset` when available. If no workspace can be verified, use the fallback below. Keep workspace registration unchanged.
4. Generate a fresh `sessionId` for creation, then use the host's returned ID. Before delivery, verify the new session's workspace membership and recorded directory. Stop delivery if placement differs or cannot be verified. If creation is uncertain, inspect the chosen ID before retrying; reuse any session already created.
5. Send `session.prompt` with a unique `requestId`, the returned `sessionId`, `mode: "queue"`, and `content: [{ "type": "text", "text": "..." }]`. Start by asking the new session to read the document at its absolute path. Include the objective, scope, and permission constraints; access settings are not assumed to transfer. Retry delivery with the same session and request IDs.
6. Return the document link, confirmed session ID, verified workspace and directory, and delivery outcome. `accepted: true` confirms input acceptance only. Check session state or history before claiming execution has started.

If authorization, interfaces, creation, placement, or delivery fail or remain uncertain, report the specific outcome and any existing session ID. Return a paste-ready prompt with the document's absolute path, objective, scope, and permission constraints. Preserve authentication boundaries.

Adapted from Matt Pocock's [handoff](https://github.com/mattpocock/skills/blob/main/skills/productivity/handoff/SKILL.md). Document composition stays with upstream; session creation and delivery are DSH additions.
