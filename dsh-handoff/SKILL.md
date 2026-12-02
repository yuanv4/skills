---
name: dsh-handoff
description: "Use /dsh-handoff to write a handoff document and start a new DSH session in the source session's workspace. Supports document-only requests. Discussing or editing this skill does not start a handoff."
argument-hint: "What should the next session do?"
disable-model-invocation: true
---

# DSH session handoff

Run this workflow when the user invokes `/dsh-handoff`. Default to the invoking session's workspace. Override the destination only when the user explicitly requests one. Discussing or editing this skill does not invoke the workflow. Keep the current session active.

## 1. Write the handoff

Read [handoff](../handoff/SKILL.md) directly and follow its document-writing instructions. Use the user's task arguments, or the current unfinished work when no task is given.

Save the document in a unique subdirectory of the host's OS temporary directory. Include the working directory or worktree, objective, scope, pending decisions, and permission constraints. Keep the document available for the next session. Read it back before proceeding.

For a document-only request, return its link and stop here.

## 2. Resolve the destination

Load `dsh-doc`. Read the installed Session Controller contract and verify the current host's session creation, workspace membership, prompt, and state interfaces. Prefer a native tool that creates an ordinary session. Otherwise, use the authenticated API Gateway at the runtime-supplied host URL.

Resolve the invoking session's registered workspace through the host. Use its `workspaceId` by default. If the user explicitly requests another destination, resolve it to an existing registered workspace and use that workspace's ID.

Create only with a verified `workspaceId`. It selects the workspace directory and attaches the new session to that workspace. Task paths and the document's temporary directory do not change the default destination.

If the selected destination has no registered workspace or its ID cannot be verified, use the fallback in step 5. This includes a source session without a workspace when no override was requested. Keep workspace registration unchanged.

## 3. Create and verify placement

The HTTP Gateway maps `session.create` to `POST /api/session/create` and `session.prompt` to `POST /api/session/prompt`. Each body wraps the named parameter as `{ "args": { "request": { ... } } }`.

Generate a fresh `sessionId`. Create with the verified `workspaceId` and the current `agentPreset` when available. Retain the chosen ID until the host returns the actual session ID. Use the returned ID for all subsequent operations.

Before delivery, verify that the new session belongs to the selected workspace and its recorded directory matches the workspace directory. If placement differs or cannot be verified, stop delivery and use the fallback in step 5.

If creation has an uncertain outcome, inspect the chosen session ID before retrying. Once a session exists, continue with that session rather than creating another.

## 4. Deliver the first prompt

Send `session.prompt` with a unique `requestId`, the returned `sessionId`, `mode: "queue"`, and `content: [{ "type": "text", "text": "..." }]`.

Start the text by asking the next session to read the document at its absolute path. Include the objective, scope, and permission constraints. Creation does not establish that the new session inherited access settings.

Retry delivery to the same session with the same `requestId` to prevent duplicate input. Check host session state or history before claiming execution has started. `accepted: true` confirms input acceptance only.

## 5. Report the result or fallback

Return the document link and the creation, placement, and delivery outcomes. Include the confirmed session ID and verified workspace and directory when available. Distinguish confirmed creation, accepted input, and observed execution.

If the user requested a full handoff and any step was skipped, failed, or remains uncertain, provide a paste-ready prompt containing the document's absolute path, objective, scope, and permission constraints. Report any existing session ID and the failed or uncertain step.

Use this fallback when authentication, authorization, or a callable interface is unavailable. Preserve authentication boundaries. A scheduled task, `dsh headless`, another DSH instance, an external background process, or a subagent is not a substitute for an ordinary session in the current host.
