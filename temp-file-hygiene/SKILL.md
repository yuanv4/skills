---
name: temp-file-hygiene
description: "Keep temporary files out of the workspace: prefer in-memory pipes/stdin/stdout, isolate required temp files in unique OS temp directories, and clean up only self-created artifacts on exit or error. Use when creating scratch scripts, debug logs, intermediate artifacts, or running temporary tests/probes. Do NOT use for user-requested deliverables or files required by project tooling."
---

# Temporary File Hygiene

- **Prefer in-memory:** Avoid temp files when pipes, stdin/stdout, or inline commands suffice.
- **No workspace pollution:** Never place scratch scripts, debug logs, or intermediate files in the repo or persistent paths, not even temporarily.
- **Isolated OS temp:** If required, use a unique directory via OS-native APIs (`mktemp -d`, `tempfile`, `os.tmpdir()`); never hardcode temp paths.
- **Safe cleanup:** Delete only self-created temp artifacts before finishing, including on error (`trap` / `try-finally`).
- **Exceptions:** User-requested deliverables and files strictly required by project tooling.
