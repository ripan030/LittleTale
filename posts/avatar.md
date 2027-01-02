---
title: "Playing with AI image models: cartoon avatars"
description: How LittleTales turns a profile photo into a cartoon on your own computer, and what happens in between.
tags: ai, computervision, showdev, beginners
series: LittleTale
published: true
---

LittleTales writes bedtime stories with your child as the hero. That got me wondering: could the hero have a face too?

I was curious about AI image models and wanted to play with some. A cartoon avatar felt like a fun excuse.

## The idea

A parent adds a photo to the child's profile. The app turns it into a few cartoon versions, the parent picks a favourite, and it appears beside each chapter.

```mermaid
flowchart TD
    A[Profile photo] --> B[Image models on your computer]
    B --> C[Cartoon avatars]
    C --> D[Pick one to show with the story]
```

Adding a photo is optional. The stories work fine without one.

## The photo stays at home

A child's photo is not something I want to send around. The image models run on your own computer, so the photo is not uploaded to make an avatar.

The models themselves are downloaded once, the first time. They are small, about 34 MB altogether.

## From photo to cartoon

A model does not see a photo the way we do. It works with numbers, and each one expects them arranged in a particular way. So there is a little work before and after.

```mermaid
flowchart TD
    A[Photo] --> B[Pre-processing]
    B --> C[Inference]
    C --> D[Post-processing]
    D --> E[Avatar]
```

- **Pre-processing:** cut out a square around the face, resize it, and turn the pixels into the numbers the model expects.
- **Inference:** run the model. It takes those numbers and produces a new set, restyled in the way it learnt.
- **Post-processing:** turn the new numbers back into pixels and save the picture.

## Five styles from one photo

Each style comes from a different model. Here is the same photo through all five.

![Five cartoon versions of one photo of a child: Canvas, Ghibli, Manga, Doodle and Toybox](assets/avatars.png)

## Still exploring

This started as curiosity and turned into one of the more fun parts of the app. There is a lot more to try, and if you have played with image models, I would love to hear what you found.
