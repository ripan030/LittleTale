---
title: What story next? Trying out a simple recommender
description: A prototype that suggests the next bedtime story from what a child enjoyed, explained without code.
tags: recommendation, showdev, learning, beginners
series: LittleTale
published: true
---

When a bedtime story ends, there is usually a next one to think about. Could the app suggest it?

I wanted to try that out. What follows is a prototype. It works, but I have not yet evaluated how good its suggestions are.

## What the parent sees

Once a child has finished a story, the home screen offers an idea, such as:

> **Magical Garden: a shy frog**

There are two buttons. **Write this** asks for that story. **Something else** offers another idea.

## Three labels for every story

To suggest something, the app needs a way to compare stories. It gives each one three labels:

| Label | Meaning | Example |
|---|---|---|
| Place | Where the story happens | Magical Garden |
| Problem | What kind of trouble the friend has | feeling shy |
| Friend | Who needs help | a frog |

A card is simply one of each.

## Learning from reactions

At the end of a story, the parent can say how it went. The app turns that into a number:

| Reaction | Number |
|---|---|
| Loved it | 1 |
| It was OK | 0.5 |
| Not really | 0 |

Not everyone rates every story. If a story has no rating, but was starred or read again, that counts as liked, though only half as much. If there is no sign at all, the app learns nothing from it.

Each label then gets its own score. If stories with frogs were enjoyed, frogs move up.

There is no machine learning model here. It is mostly counting, which was a comfortable place to start.

## Picking the next idea

```mermaid
flowchart TD
    A[Past stories and reactions] --> B[List possible ideas]
    B --> C[Drop recent and turned-down ones]
    C --> D{Try something new?}
    D -->|Usually no| E[Pick the highest score]
    D -->|Sometimes yes| F[Pick at random]
    E --> G[Show the card]
    F --> G
```

Two rules keep it from getting dull:

- **No quick repeats:** problems and friends from the last three stories are left out, where possible.
- **Some surprise:** about one time in four, the idea is picked at random.

Without that second rule, a child who loved one frog story might keep getting frogs, and never find out that they also like tortoises.

## From idea to story

The idea goes to the AI story writer only when the parent asks for it.

```mermaid
sequenceDiagram
    participant Parent
    participant App
    participant AI as Story writer

    App->>Parent: How about a shy frog?
    Parent->>App: Write this
    App->>AI: Theme, shy, frog
    AI-->>App: Story and its labels
    App->>App: Save for next time
```

The reactions and scores stay on the computer. The writer is not sent them, only the idea that was asked for.

## What it cannot do yet

- **The story may not match the card.** The app asks for a shy frog, but does not check that it got one.
- **Labels are scored one at a time.** It cannot learn something like "rabbits, but only in the garden".
- **Turned-down ideas are forgotten** when the app is closed.

## Still experimenting

This is an early attempt, and I am still learning. The next step is to use it for longer and see whether the suggestions are any better than picking at random.
