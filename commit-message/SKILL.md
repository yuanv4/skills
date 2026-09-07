---
name: commit-message
description: Use when creating a Git commit message.
---

# Commit Message

Write a short, accurate Git commit message for the actual change.

## Output

Return only the commit message. Do not include commentary, metadata, or raw
Git diff output.

## Rules

- Follow repository-local commit-message conventions first.
- Use the Conventional Commits structure: `<type>[optional scope][!]: <description>`.
- The `type` prefix is required and must be a noun such as `feat`, `fix`, `docs`,
  `refactor`, `test`, `build`, `ci`, `chore`, `perf`, or `style`.
- Use `feat` for a new feature and `fix` for a bug fix; other types are allowed
  when they accurately describe the change.
- Add a scope in parentheses when useful, for example `fix(parser): ...`.
- Use `!` immediately before `:` for a breaking change, for example `feat(api)!: ...`.
- Write the subject and optional body in Chinese.
- Use only a subject when it fully describes the change.
- Add a body only when it provides useful context not already in the subject.
- Add footers only when needed; each footer uses `Token: value` or `Token #value`.
  Use hyphens instead of spaces in footer tokens, except for `BREAKING CHANGE`.
- Describe actual changes only; do not invent metadata.

## Format

- The subject must match `<type>[optional scope][!]: <description>`.
- Use lowercase, consistent type names and an imperative, action-oriented description.
- Keep the subject to about 50 characters.
- Do not end the subject with punctuation.
- Separate a body from the subject with one blank line.
- Separate footers from the body, or subject when there is no body, with one blank line.
- Wrap body and footer lines at 72 characters.
- For breaking changes, use either the `!` marker or
  `BREAKING CHANGE: <description>` as a footer; the footer token must be uppercase.
- Keep the body and footers concise.

## Examples

```text
feat: 增加显式指定引擎根目录的参数
fix(parser): 修复数组解析
feat(api)!: 删除旧版认证接口

BREAKING CHANGE: 认证接口不再接受旧版令牌
```
