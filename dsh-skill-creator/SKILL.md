---
name: dsh-skill-creator
description: Create, refactor, audit, or migrate Agent Skills (SKILL.md) for DeepSeek Harness (dsh). Use when turning a repeatable workflow or convention into a skill, fixing trigger issues, porting Claude/OpenAI/Codex skills, or when asked to 创建/改造/迁移/优化 skill. Do NOT use for one-off tasks or writing dsh Cordis plugins.
---

# Skill Creator (dsh)

Build lean, compaction-safe skills aligned with DeepSeek Harness (`dsh`) discovery, catalog rendering, and progressive-disclosure mechanics.

## 1. Scope First (Minimal Clarification)

Infer what is already clear from context; only ask for missing essentials:
1. **Job & done criteria**: What repeatable task does this skill solve, and how is output verified?
2. **Trigger boundary**: 2–3 realistic phrasings that MUST trigger it, plus 1–2 adjacent "near-miss" phrasings that must NOT trigger it.
3. **Target scope & path**:
   - Project-scoped: `<repo>/.dsh/skills/<name>/SKILL.md` (dsh-only) or `<repo>/.agents/skills/<name>/SKILL.md` (shared across agents).
   - User-global: `~/.dsh/skills/<name>/SKILL.md` or `~/.agents/skills/<name>/SKILL.md`.
   - Never nest skills recursively (`**/SKILL.md` is not discovered) and never place custom skills under `~/.dsh/skills/.system/`.
4. **Invocation policy**:
   - Model + User (default): omit invocation flags.
   - Manual-only via `/name` (recommended for destructive, high-privilege, or rare workflows): `disable-model-invocation: true`.
   - Model-only (hidden from `/` list): `user-invocable: false`.

## 2. Hard Constraints for `dsh`

### Frontmatter (Fail-Closed)
- **`name`**: Strict kebab-case (`^[a-z0-9]+(?:-[a-z0-9]+)*$`), matching the folder name (or flat filename).
- **`description` <= 500 characters (HARD LIMIT)**: `dsh-tool-skill` truncates catalog descriptions at `catalogDescriptionMaxLength` (default `500`). Fit **what** it does, **when** to trigger (including real user keywords/languages), and **when NOT** to trigger inside 500 chars.
- **Omit `whenToUse`**: Although parsed at the metadata layer, `dsh-tool-skill` omits `whenToUse` from both the model-facing catalog and skill-load output. Put all trigger routing logic in `description`.
- **Unquoted booleans only**: `disable-model-invocation` and `user-invocable` MUST be unquoted YAML booleans (`true` / `false`). Invalid keys or quoted strings cause `dsh` to drop the skill silently.

### Single-File Size & Compaction Safety
- **Every loaded file <= 8,192 characters (HARD LIMIT; target <= 6,000)**: `dsh` injects loaded skill content as tool results. When long sessions trigger `compaction-tool-result-pruner`, tool results over `8,192` chars lose their middle section (retaining head `4,096` + tail `1,024` chars).
- Keep `SKILL.md` and each file under `references/` strictly within `8,192` chars. Split large specs, tables, or troubleshooting matrices into focused, topic-scoped files in `references/`.
- Place non-negotiable rules and final checklists near the top or bottom of the file as extra defense against truncation.

### Progressive Disclosure & Resource Wiring
- **Explicitly reference every bundled file**: `dsh` does NOT auto-enumerate files in a skill directory. Every file under `references/`, `scripts/`, or `assets/` MUST be referenced by relative path in `SKILL.md` with an explicit condition stating *when* to read or run it.
- **Keep instructions lean**: Assume model competence. Omit generic tutorials; keep only non-obvious workflows, exact commands/APIs, hard constraints, and proven failure modes.
- **Match freedom to fragility**: Use principles/checklists for open tasks; use exact commands, templates, or cross-platform scripts (`scripts/`, preferring Python/Node) for fragile or deterministic steps.

## 3. Authoring & Migration Workflow

1. **Choose minimal layout**:
   ```text
   <skill-name>/
   ├── SKILL.md          # Core workflow (<= 8,192 chars) + explicit resource links
   ├── references/       # On-demand docs/schemas (each <= 8,192 chars)
   ├── scripts/          # Deterministic, cross-platform helper scripts
   └── assets/           # Static templates or boilerplate copied into output