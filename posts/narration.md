---
title: Can my laptop read a bedtime story aloud?
description: Trying out text to speech on an ordinary computer, with background audio and sentence highlighting.
tags: ai, texttospeech, showdev, beginners
series: LittleTale
published: true
---

LittleTales writes stories for a parent to read aloud. I wondered whether the app could also play one back later, and whether an ordinary laptop could manage that on its own.

So I tried it. This is a prototype, and I am still learning as I go.

## What you can do

At the end of a story, you can ask for its audio in one of three tones: **Cheerful**, **Warm** or **Bedtime**. There is a short sample of each to hear first.

![The end of a story, asking which tone to use for the audio](assets/tone-choice.png)

## Keeping it on your computer

The voice comes from **Kokoro**, an open text-to-speech model. It runs on your own computer, so story text is not sent anywhere to be read.

The app asks before downloading the voice the first time. It is about 350 MB, and needs about 800 MB of disk space to unpack.

## From text to speech

The model is not handed the whole chapter at once. The app feeds it one sentence at a time.

```mermaid
flowchart TD
    A[Chapter text] --> B[Split into sentences]
    B --> C[Turn each sentence into audio]
    C --> D[Add short pauses]
    D --> E[Join into one chapter audio]
```

Working sentence by sentence also means the app can stop partway if it needs to.

## Making it in the background

Speech takes time to make. On an older laptop, a second of audio takes about a second to produce, so a story needs around two minutes.

Nobody wants to stare at a spinner for that long. The app makes the audio in the background, and you can carry on using it.

```mermaid
sequenceDiagram
    participant Parent
    participant App
    participant Voice as Voice model

    Parent->>App: Make Bedtime audio
    App-->>Parent: Working on it
    loop Each sentence
        App->>Voice: One sentence
        Voice-->>App: Audio
    end
    App-->>Parent: Play is ready
```

## Highlighting the spoken sentence

While the audio plays, the sentence being spoken is highlighted, and the text scrolls to keep it in view.

![A chapter with the sentence being spoken highlighted](assets/highlight.png)

It turned out to need no extra AI. Since the audio is made one sentence at a time, the app can note when each one starts. During playback, it checks how far it has got and highlights the matching sentence.

## Still exploring

There is plenty left to try, such as other voices and better pacing. If you have experimented with text to speech on your own computer, I would love to hear what worked for you.
