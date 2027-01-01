---
title: How LittleTales writes a bedtime story
description: A high-level look at a story generation pipeline that plans, checks and rewrites before a child hears a word.
tags: ai, llm, architecture, showdev
series: LittleTale
published: true
---

LittleTales writes bedtime stories in which your child is the hero. Halfway through, the child makes a choice, and the story follows it.

Asking an AI model for a story takes one request. Asking for a story that **makes sense**, is **safe**, and **arrives in a shape the app can use** takes a little more. This post walks through how that works.

![A LittleTales story being read, one chapter at a time](assets/reading-screen.png)

## The big picture

A story is written in two halves, with the child's choice in between.

```mermaid
flowchart LR
    A[Child and theme] --> B[Write chapters 1 and 2]
    B --> C[Check the draft]
    C --> D[Child picks A or B]
    D --> E[Write chapters 3 and 4]
    E --> F[Check the draft]
    F --> G[Story saved]
```

Why two halves? The ending can then be written for what the child actually picked.

## Step 1: Describe what we want

The app does not just say "write a story". It fills in a prompt template with:

- **The child:** name, age and favourite things
- **The theme:** for example a magical garden or a trip to the moon
- **Safety rules:** no scary monsters, and nothing risky that a child might copy
- **Earlier stories:** short summaries, so that the same plot does not come back

## Step 2: Plan before writing

A child asks "why?" at every step, so the story needs answers. The AI is told to fill in a plan before it writes any of the story:

| Question | Example |
|---|---|
| What does the friend want? | A little star wants to shine, but feels shy |
| What caused this? | A big cloud said it was too small |
| What is tried first? | The child says "be brave". It is not enough |
| Choice A | Hum a soft song together |
| Choice B | Make a paper light to shine beside it |

Both choices must really solve the problem. There is no wrong answer for the child to pick.

## Step 3: Check the shape

The AI replies with structured data: a title, chapters, a question and two choices, each in its own field.

The app checks that everything is present and of the right kind. A reply with a missing chapter or a third choice is thrown away. Never assume that an AI followed your format.

## Step 4: Ask a second AI to judge

A well-formed story can still be a bad one. So a second model, the **judge**, reads each draft and answers two kinds of question.

| Must pass, or it is never shown | Should pass, or it is rewritten |
|---|---|
| Is it safe? | Is the friend's problem clear? |
| Is the language right? | Does the solution really work? |
| Is there nothing risky to copy? | Do the two choices fit the problem? |
| Does the ending follow the choice? | |

It also scores qualities such as logic, easy words, flow and charm.

## Step 5: Revise, but not forever

Each half gets at most three drafts.

```mermaid
sequenceDiagram
    participant App
    participant Writer as Writer AI
    participant Judge as Judge AI

    App->>Writer: Prompt
    loop Up to 3 drafts
        Writer-->>App: Draft
        App->>App: Check the shape
        App->>Judge: Is this story good?
        Judge-->>App: Checks and scores
        alt Passes
            Note over App: Stop and use this draft
        else Needs work
            App->>Writer: Fix these points
        end
    end
    Note over App: If none passed, use the best safe draft
```

A few rules keep this sensible:

- The **best draft so far** is the one revised.
- If revising it did not help, the next draft **starts afresh**.
- A blocked draft is **never** shown or revised.
- If every draft is blocked, there is no story. That is better than an unsafe one.

## When things go wrong

AI services are sometimes slow or unavailable, so the pipeline plans for it.

- **The writer fails:** a backup model can take over.
- **Something is interrupted:** every stage is saved, so the story can be resumed later.
- **The judge is unavailable:** the story is shown without that check, unless an earlier draft had already been blocked.

The last one is a trade-off. It favours having a story at bedtime over checking every draft, and a parent reads it aloud.

## Conclusion

Generating a story with AI is straightforward. Generating one that is coherent, safe and dependable enough to read to a child requires a carefully designed process around the model.

The LittleTales pipeline provides that process. It gives the model clear context, asks it to plan before writing, verifies the format of every reply, and uses a second model to judge the content. When a draft falls short, it is revised within a fixed limit, and a draft found to be unsafe is not shown.

No system of this kind is perfect. An AI judge can make mistakes, and when it is unavailable a story may be shown without its review. A parent reading the story aloud therefore remains an important safeguard.
