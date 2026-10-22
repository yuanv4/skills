---
name: commit
description: Required whenever executing any Git commit, including amend; also use when drafting or reviewing a commit message.
---

# Commit

Use before every `git commit`, including `--amend`, and when drafting or reviewing
commit messages. Drafting a message or existing staging does not authorize a commit.

## Message requirements

- **Chinese is mandatory** for the subject description and explanatory body,
  including message-only requests. Only an explicit user request for another
  language or exact wording overrides this; repository conventions, English history,
  and parent-agent drafts do not. Keep types, scopes, footer tokens, identifiers,
  paths, and product names unchanged where appropriate.
- Default to Conventional Commits: `<type>[optional scope][!]: <description>`.
  Use lowercase types: `feat` for features, `fix` for bugs, or an accurate type such
  as `docs`, `refactor`, `test`, `build`, `ci`, `chore`, `perf`, or `style`.
  Repository conventions may override formatting, but not the language requirement.
- Describe actual changes only. Use an action-oriented subject of about 50
  characters, without ending punctuation; add a scope when useful.
- Add a body only for useful context and footers only when needed. Separate sections
  with blank lines; wrap body/footer lines at 72 characters.
- Mark breaking changes with `!` before `:` or a `BREAKING CHANGE: <description>`
  footer. Other footers use `Token: value` or `Token #value`, with hyphens in tokens.

## Commit workflow

1. **Inspect:** Read repository instructions and conventions. Check branch/status,
   recent commits, and staged, unstaged, and untracked changes. Before an authorized
   amend, also inspect the current commit.
2. **Scope:** Confirm commit authorization and intended paths/hunks; ask if unclear.
   Stage only intended changes, never blanket `git add .` or `git add -A`.
   Preserve unrelated work and staging; stop if scope cannot be separated safely.
3. **Validate:** Run appropriate checks and disclose failures or blockers. Reinspect
   the exact staged diff and status; resolve accidental staging before proceeding.
4. **Commit:** Derive the message from that staged diff. Check the actual message
   passed to Git for Chinese prose and correct format; rewrite English drafts.
   Commit only the authorized scope. Keep hooks and signing enabled; if a hook
   fails, inspect its output and worktree/index changes instead of bypassing it.
5. **Verify:** Check the resulting commit ID, subject, included files, and remaining
   `git status`. Report the hash/subject, checks or failures, and remaining changes.

Do not amend, rewrite history, perform destructive operations, or push without
explicit authorization. Never silently expand the commit scope or invent checks.

## Message-only requests

Use the user-specified diff/scope; otherwise inspect the staged diff. If empty,
inspect unstaged and untracked changes without staging. Describe only the intended
change; ask for scope or evidence if unclear. Return only the message—do not commit
or push.

## Examples

```text
fix(parser): 修复数组解析
```

```text
feat(api)!: 删除旧版认证接口

BREAKING CHANGE: 认证接口不再接受旧版令牌
```
