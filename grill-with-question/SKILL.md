---
name: grill-with-question
description: "Stress-test a plan, design, spec, or architecture through DSH question cards (拷打方案、追问需求、澄清设计、grill me). Capture resolved domain terms and significant decisions. Prefer this over plain grilling for interactive DSH interviews. Excludes direct coding, single quick questions, plain-text Q&A requests, and requests to edit this skill."
---

# Grill with question cards

Interview the user through `ask_user_question` until the relevant design decisions are resolved or explicitly deferred. Use the user's language. Discussing or editing this skill does not start an interview.

## 1. Establish the topic and dependencies

Load `grilling` for interview depth and decision dependencies. Load `domain-modeling` for vocabulary and decision capture. This skill replaces `grilling`'s Markdown questionnaire with question cards and limits each batch to independent questions.

If a dependency is unavailable, continue with its essentials: probe assumptions, trade-offs, and edge cases; keep resolved terms and decisions in the conversation when documentation guidance is unavailable.

Use the topic already supplied. If none is available, ask for the plan, design, or decision through `ask_user_question`.

## 2. Prepare each round

Inspect relevant code, documents, or configuration before asking for discoverable facts. Reuse facts already established; investigate new uncertainties as they arise. Research can proceed independently, but defer questions that depend on its results.

Track settled decisions, unanswered decisions, and deferred items. Ask only questions whose prerequisites are settled. Batch up to four independent questions, prioritizing choices that determine the remaining scope. Probe vague answers, contradictions, and concrete failure cases in later rounds.

## 3. Deliver question cards

Use `ask_user_question` for interview questions and final confirmation. Put any necessary comparison or architecture context in a brief message before the call. Keep the question itself self-contained and avoid duplicating it in chat.

- Give each question a stable, unique `id`, a short `header`, and a concise `question`.
- When alternatives are meaningful, use concise option `label` values and explain trade-offs in `description`. Put a recommended option first and append `(Recommended)` to its label when you have a justified recommendation.
- For open-ended questions, omit `options`. Offer a default only when the available evidence supports one.
- Set `multi_select: true` only when choices can be combined.
- Use only fields exposed by the current tool schema. An unanswered or pending call is not approval.

## 4. Process answers and capture decisions

Treat custom text as the user's stated intent. In single-select answers it takes precedence over a conflicting selection. In multi-select answers it supplements selections; clarify contradictions before using them.

A skipped item has no selection and no custom text. Record it as deferred, without assuming an answer or permission, and do not ask it again. Continue independent branches. If remaining work depends on the skipped decision, report the dependency and leave that work unresolved.

Recompute which questions are ready after each round. Capture resolved terms using `domain-modeling` and the project's existing glossary conventions. Offer ADRs only for decisions meeting that skill's criteria. Respect the user's document-editing constraints; keep notes in the conversation when project writes are outside scope.

## 5. Close or recover

When no further questions are ready, summarize agreed decisions, deferred items, and open risks. If all relevant decisions are settled, use a final question card to confirm shared understanding. Reopen only affected branches when the user requests changes. If confirmation is skipped, report the summary as unconfirmed.

Follow the user's existing implementation authorization after the interview; confirmation of the summary alone does not authorize new implementation work. If the user asks to stop, end with the current decisions and unresolved items.

If a question call is cancelled, keep the item unresolved and do not reopen the card automatically. If the tool is unavailable or fails, explain the limitation and offer plain-text continuation. Switch formats only after the user chooses it. If running as a delegate without access to question cards, return the unresolved questions to the parent agent.
