---
title: "Behind the buttons: how a story app stays responsive"
description: How one app stays responsive while it writes stories and makes audio, explained with two diagrams.
tags: cpp, qt, architecture, beginners
series: LittleTale
published: true
---

LittleTales waits a lot. An AI model takes a while to write a story, and turning that story into speech takes a couple of minutes. Yet the buttons should still respond.

This post follows one story from start to finish, to see who does what behind the screen.

## How it all starts

```mermaid
sequenceDiagram
    actor Parent
    participant Main as Main thread (UI)
    participant Voice as Narration worker
    participant Story as Story worker

    Note over Main: main() starts
    Main->>Voice: Create thread
    Main->>Main: Load the screens

    loop app.exec() event loop
        Main-->>Parent: Display screen
        Parent->>Main: Click
        Main->>Story: Write story (thread created on first use)
        Story-->>Main: Story ready
        Main-->>Parent: Display story
    end
```

- **Before `app.exec()`:** the main thread creates the narration worker and loads the screens.
- **Inside `app.exec()`:** the main thread goes round a loop, showing screens and handling clicks. This is why it is called the UI thread. The call returns only when you close the window.
- **Story worker:** it does not exist until a click first needs it.

## The whole flow

```mermaid
sequenceDiagram
    actor Parent
    participant UI as UI thread
    participant Story as Story worker
    participant Voice as Narration worker

    UI->>UI: Read saved stories
    UI-->>Parent: Home screen

    Parent->>UI: Pick a theme
    UI-->>Parent: Writing your story
    UI->>Story: Write the opening
    Story->>Story: Ask the AI and wait
    Story->>Story: Check and save
    Story-->>UI: Opening ready
    UI-->>Parent: Chapters 1 and 2

    Parent->>UI: Pick A or B
    UI->>Story: Write the ending
    Story->>Story: Ask the AI and wait
    Story->>Story: Check and save
    Story-->>UI: Ending ready
    UI-->>Parent: Chapters 3 and 4

    Parent->>UI: Make the audio
    UI->>Voice: Here is the story text
    UI-->>Parent: Working on it
    Voice->>Voice: Make audio, chapter by chapter

    Parent->>UI: Open the story library
    UI-->>Parent: Story shows Making
    Voice-->>UI: Audio ready
    UI-->>Parent: Story shows Play
```

## Reading the diagram

**Home screen.** Reading the list of saved stories is quick, so the UI thread does it itself.

**Writing a story.** This is slow, so the UI thread hands it to the story worker and shows a "Writing your story" screen. The worker asks the AI model and waits. It is the worker that waits, not the screen.

**The choice.** Nothing runs while the child thinks. When they pick, the story worker gets a second job.

**The audio.** The UI thread passes the story text to the narration worker and carries on. You can browse the library while the audio is still being made.

## How the threads stay out of each other's way

**Only the UI thread changes the screen.** A worker never draws anything. It sends its result back, and the UI thread decides what to show.

**Results join a queue.** The UI thread keeps a to-do list of clicks and messages. A worker cannot interrupt it. It adds "here is your result" to the list, and the UI thread gets to it in turn.

**Shared things are locked.** The UI thread and the story worker both use the saved stories. A lock lets only one of them in at a time, like a single key to a storeroom.

**Stopping is a request.** If you press Cancel while a story is being written, the app does not kill the worker. It raises a flag, and the worker stops when it notices.

## Conclusion

Keeping an app responsive comes down to a simple habit: let slow work happen away from the screen, and update the screen only once the answer is back.
