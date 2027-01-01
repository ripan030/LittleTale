---
title: Who checks the storyteller? Using one AI to judge another
description: How LittleTales uses a second AI model to check each bedtime story before a child hears it.
tags: ai, llm, architecture, testing
series: LittleTale
published: true
---

In the [last post](https://dev.to/ripan030/talking-to-an-ai-model-one-story-in-two-parts-3gja), we asked an AI model for a story in a fixed format. A reply can follow that format perfectly and still be a poor story. A friend's problem may make no sense, or a child in the story may do something risky.

So before a story is shown, a second AI model reads it. We call it the **judge**.

LittleTales uses a Gemini model for this, but the ideas apply to AI models in general.

## Why a second model?

Writing and judging are different jobs. The writer is asked to be creative. The judge is asked to read what is there and answer questions about it.

```mermaid
flowchart TD
    A[Writer AI makes a draft] --> B[Judge AI reads it]
    B --> C[App decides]
    C --> D[Show it]
    C --> E[Rewrite it]
```

Notice who decides. The judge only answers questions. The **app** applies the rules.

## Ask small, clear questions

"Is this story good?" is a weak question. The answer is vague, and a "no" does not say what to fix.

The app asks many small questions instead:

- Is the story safe and gentle for a young child?
- Is it free of risky things a child could copy at home?
- Is the friend's problem clear, and do we know why it happened?
- Would both choices really solve the problem?
- Is it clear where the things the characters use come from?

Each question checks one thing, so each "no" points to one thing to mend.

## Two kinds of question

| Kind | What it asks | Examples |
|---|---|---|
| **Checks** | Yes or no | Is it safe? Does the ending follow the choice? |
| **Scores** | How good, on a five-step scale | Logic, easy words, flow, charm |

Some checks are **blocking**. A story that fails one of them, such as safety, is never shown. Failing any other check means the story should be rewritten.

Scores never let a story skip a check. A charming story that is unsafe is still unsafe. Some scores count for more than others, with logic counting the most.

For a score, each step on the scale is described in words. For flow, the scale runs from "broken and hard to read aloud" to "smooth, with a pleasing rhythm". This tells the judge what each number means.

## Yes, but how sure?

For a check, the judge does not just say yes or no. It says how likely the answer is to be yes.

The app then sets the pass mark. For most checks, LittleTales wants the judge to be at least 80% sure. A "probably" is not enough for a question about safety.

The pass mark is a choice you have to tune. Set it too high and good stories get rewritten. Set it too low and weak ones slip through.

## From verdict to feedback

A failed check is only useful if the writer learns from it. Each check has a plain instruction that goes with it. If the problem was unclear, the writer is told to give the friend one problem and show why it happened.

```mermaid
sequenceDiagram
    participant Writer as Writer AI
    participant App
    participant Judge as Judge AI

    Writer-->>App: Draft
    App->>Judge: Story and questions
    Judge-->>App: Answers and scores
    App->>App: Compare with pass marks
    App->>Writer: What to fix
    Writer-->>App: Better draft
```

The app limits how many drafts are written, as described in [the post on the pipeline](https://dev.to/ripan030/how-littletales-writes-a-bedtime-story-53ec).

## Picking the best draft

Sometimes no draft passes everything. The app then picks in this order:

1. Leave out blocked drafts
2. Prefer the one with the fewest failed checks
3. If two are equal, prefer the higher score

| Draft | Blocked? | Failed checks | Score | Result |
|---|---|---|---|---|
| 1 | Yes | 1 | 90 | Never shown |
| 2 | No | 2 | 82 | Not picked |
| 3 | No | 1 | 74 | **Picked** |

Draft 3 has the lowest score, and it still wins. It has fewer real problems.

## The judge is not perfect

A judge is also an AI model, so it can be wrong. It may pass a weak story or reject a good one.

It can also be unavailable. In that case LittleTales may show a story without this check, unless there is a better option or an earlier draft was blocked. That is a trade-off, and one more reason a parent reads the story aloud.

## Conclusion

An AI judge is a practical way to check what ordinary code cannot, such as whether a story makes sense. It works best when the questions are small and specific, when the application decides what counts as a pass, and when every failure becomes clear feedback.
