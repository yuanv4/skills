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
- Write the subject and optional body in Chinese.
- Use only a subject when it fully describes the change.
- Add a body only when it provides useful context not already in the subject.
- Describe actual changes only; do not invent metadata.

## Format

- Use an imperative, capitalized subject.
- Keep the subject to about 50 characters.
- Do not end the subject with punctuation.
- Separate a body from the subject with one blank line.
- Wrap body lines at 72 characters.
- Keep the body concise.
