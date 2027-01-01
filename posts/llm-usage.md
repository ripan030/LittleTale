---
title: Talking to an AI model, one story in two parts
description: How LittleTales asks an AI model for structured, coherent stories, explained without code.
tags: ai, llm, architecture, beginners
series: LittleTale
published: false
---

In the [previous post](https://dev.to/ripan030/how-littletales-writes-a-bedtime-story-53ec), we saw how LittleTales plans, checks and rewrites a bedtime story. This post looks closer at the conversation with the AI model itself: what the app asks for, and what it sends.

LittleTales uses Google's Gemini, but the ideas here apply to AI models in general.

## Two requests, one story

A child makes a choice halfway through each story. So the app does not ask for the whole story at once. It asks for the opening, waits for the child, and then asks for the ending.

```mermaid
flowchart TD
    A[Request 1: the opening] --> B[Child picks A or B]
    B --> C[Request 2: the ending]
```

## Giving clear instructions

Each request starts with instructions, much like a brief for a human writer:

- **Who to be:** a warm storyteller for children
- **Who the story is for:** the child's name, age and favourite things
- **Where it happens:** the theme, its setting and its tone
- **How it should sound:** small words, short sentences, characters who talk
- **What to avoid:** anything frightening, or risky for a child to copy

## Asking for structure, not just text

If you ask a model for a story, you get a wall of text. A person can read it, but an app cannot reliably tell where a chapter ends or which lines are the choices.

The answer is **structured output**. Along with the instructions, the app sends a description of the reply it expects: which fields, of what kind, and how many. The model then fills them in, like a form.

For the opening, the form looks like this:

| Field | What the app does with it |
|---|---|
| Plan | Guides the writing, and is never shown to the child |
| Title and characters | Names the story and keeps track of who is in it |
| Two chapters | Shows them one at a time |
| Question and two choices | Puts them on screen for the child to pick |
| An outline for each choice | Keeps it for writing the ending |
| A short summary | Helps later stories avoid the same plot |

The form can be strict: exactly two chapters, exactly two choices. The app still checks the reply, because a model can fail to follow it.

## Asking it to think first

The first field in the form is the plan. The model has to settle a few things before it writes the story:

- What does the friend want, and what is in the way?
- What does the child try first, and why is it not enough?
- What are two things that would really work?

Suppose a little star wants to shine but feels shy. The plan might say that humming a song would calm it, or that a paper light beside it would give it company. With that settled, the chapters can lead naturally to those two choices.

Without a plan, a model may start writing and only later discover that it has no good ending.

## The model does not remember

When the app asks for the ending, the model has no memory of writing the opening.

If the ending should match, the app has to send the story back.

## Building a coherent ending

The second request carries everything the ending depends on:

- The title and characters
- The full text of the first two chapters
- The choice the child made
- The outline prepared for that choice
- The same child, theme, style and safety rules

```mermaid
sequenceDiagram
    participant Child
    participant App
    participant AI as AI model

    App->>AI: Instructions and reply format
    AI-->>App: Plan, two chapters, two choices
    App->>Child: Show the chapters and ask
    Child-->>App: Picks a choice
    App->>AI: The story so far and the choice
    AI-->>App: Plan, two more chapters
    App->>Child: Show the ending
```

The model plans again here too. It restates the friend's problem as the first chapters told it, and explains how the chosen action solves it. This keeps the ending tied to what the child has already heard.

The outline is a guide, not a script. The model may mend its steps, but the child in the story must do what was chosen.

## A good format is not a good story

Structured output makes sure the reply has the right shape. It cannot tell whether the story makes sense or is safe to read. LittleTales uses a second AI model to judge that, which is a topic for its own article.

## Conclusion

Using an AI model well is mostly about what you give it and what you ask back. Clear instructions set the direction. Structured output makes the reply usable by software. Asking for a plan encourages the model to think before it writes. Sending the earlier chapters and the child's choice holds the two parts of the story together.
