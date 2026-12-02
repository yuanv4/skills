---
name: dsh-grill-me
description: "Use /dsh-grill-me for a DSH question-card interview that sharpens a plan or design (拷打方案、追问需求、澄清设计). Adapts Matt Pocock's grilling workflow with domain terminology and decision capture. Excludes direct implementation, single quick questions, plain-text Q&A, and editing this skill."
disable-model-invocation: true
---

# DSH grill me

Sharpen the user's plan through `ask_user_question` cards. Use the topic already supplied; ask for it through a card only when missing. Editing or discussing this skill does not start an interview.

## Upstream and dependencies

This is a DSH adaptation of Matt Pocock's [grill-me](https://github.com/mattpocock/skills/blob/main/skills/productivity/grill-me/SKILL.md) and [grill-with-docs](https://github.com/mattpocock/skills/blob/main/skills/engineering/grill-with-docs/SKILL.md). The local name is `dsh-grill-me`; the upstream entry points have different names.

At interview start, load `grilling` for the interview method and `domain-modeling` for glossary and ADR rules. Follow their guidance with the DSH overrides below. Load these model-invocable dependencies directly rather than invoking their manual-only entry points.

If `grilling` is unavailable, track a design tree: each decision unlocks dependent decisions. Research discoverable facts yourself, ask the user for decisions, give recommendations, and probe assumptions, trade-offs, contradictions, and concrete edge cases. If `domain-modeling` is unavailable, keep resolved terms and decisions in the conversation.

## DSH question delivery

Replace `grilling`'s Markdown questionnaire with `ask_user_question` for every interview question and final confirmation. Use the user's language. Put supporting context before the call without repeating the questions in chat.

Work the upstream decision frontier in batches of up to four independent questions. A frontier contains only decisions whose prerequisites are settled. If more questions are ready, cover the rest in later calls. Wait for answers before asking dependent questions. Research still in progress leaves its dependent questions unready; continue other branches.

For each card:

- Use a stable, unique `id`, a short `header`, and a self-contained `question`.
- Give a recommended answer and explain why. If facts do not support a recommendation, state the missing information instead of inventing a default.
- For meaningful alternatives, use concise option `label` values and trade-offs in `description`. Put the recommendation first and append `(Recommended)` to its label.
- For open-ended answers, omit `options`. When proposing a default, phrase the question so an explicit "yes" accepts it.
- Set `multi_select: true` only when choices can be combined. Use only fields in the current tool schema.

## Answers and progress

Recompute the frontier after each round. Custom text takes precedence over a conflicting single selection and supplements multiple selections. Clarify contradictions before treating a decision as settled.

A skipped item has no selection and no custom text. Record it as deferred, assume neither an answer nor permission, and do not ask it again. Continue independent branches. Report any work blocked by the deferred item. Pending responses and cancelled calls also leave decisions unresolved; do not reopen cancelled cards automatically.

Capture resolved terms and qualifying decisions through `domain-modeling` as they arise. Respect project documentation conventions and the user's write constraints. Keep notes in the conversation when file edits are outside scope.

## Completion and recovery

Finish when every relevant branch has been examined. Summarize agreed decisions, deferred items, and open risks. An empty ready frontier with unresolved dependencies is blocked or deferred work, not a completed design.

When decisions are settled, confirm shared understanding through a final card. A skipped confirmation leaves the summary unconfirmed. Reopen affected branches when the user requests changes; stop when asked. Summary confirmation alone does not authorize implementation. Preserve any implementation authorization the user already gave.

If question cards are unavailable or fail, explain the limitation and offer plain-text continuation. Switch only after the user chooses it. A delegate unable to ask the user returns the unresolved questions to its parent.
