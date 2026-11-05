---
name: grill-with-question
description: "Grill the user about a plan or design through ask_user_question, capturing resolved domain terms and significant decisions as we go."
---

# Grill through interactive questions

1. Load `grilling` and `domain-modeling` with the `skill` tool. Follow their interview and documentation rules, with the question-delivery override below.
2. If the interview topic is missing, use `ask_user_question` to ask what plan, design, or decision the user wants to stress-test. Otherwise, start with the current topic directly.
3. For each round, identify the frontier of decisions whose prerequisites are settled. Submit those independent questions together in the `questions` array of `ask_user_question`, then wait for the tool's user answers before advancing. Questions that depend on an unanswered question belong to a later round.
4. Use stable, unique question `id` values, a short `header`, and a self-contained `question` in the user's language. Include your recommended answer and its rationale so that “yes” accepts it. When there are meaningful alternatives, provide `options` with concise trade-offs; put the recommendation first and append `(Recommended)` to its label. Omit options for genuinely open-ended questions. Use `multi_select` only when choices can be combined.
5. Recompute the frontier from the user's answers. Probe vague answers, contradictions, assumptions, and edge cases through further `ask_user_question` calls; look up discoverable facts rather than asking the user to supply them. Capture resolved domain terms and offer qualifying ADRs according to `domain-modeling`.
6. When the frontier is empty, summarize the agreed decisions and use `ask_user_question` to confirm shared understanding before implementing the plan. If the user requests changes, reopen the affected branches; if they ask to stop, stop the interview.

## Question-delivery override

While this skill is active, `ask_user_question` replaces `grilling`'s Markdown question-round format for every interview question and confirmation. Ordinary messages may provide brief context or summaries; the questions themselves go in the tool call, not a duplicate text questionnaire. If the tool is unavailable or fails, explain the limitation and ask whether to continue in plain text rather than silently switching delivery modes.
