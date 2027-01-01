---
title: LittleTales - stories where your child is the hero
description: A hobby app that writes personalised, interactive stories for young children.
tags: cpp, qt, ai, showdev
series: LittleTale
published: true
---

**Every child deserves to be the hero of their own story.**

LittleTales is an AI-powered storytelling application that creates personalized, interactive stories for young children. Children become the protagonists of imaginative adventures, explore magical worlds, meet interesting characters, and make simple choices that shape how their stories unfold.

Every story is unique, personal, and created around the child's imagination.

## 🌟 What is LittleTales?

Traditional children's stories follow a fixed narrative. LittleTales brings a new dimension to storytelling by allowing children to participate in their own adventures.

A child can explore a magical forest, travel through space, discover underwater worlds, or embark on exciting adventures — with themselves as the main character.

At an important moment in the story, the child makes a choice. That decision influences the direction of the adventure and leads to a personalized ending.

## 🎯 Key Features

- **Personalized Stories:** Children become the main characters in their own stories.
- **Creative Adventures:** Explore different themes, magical worlds, and imaginative settings.
- **Interactive Storytelling:** Make meaningful choices that influence how the story unfolds.
- **AI-Powered Narratives:** Discover fresh stories generated with the help of AI.
- **Photo Avatars:** Turn a child's photo into a cartoon avatar, made on your own computer.
- **Story Library:** Keep completed stories and revisit favorite adventures.
- **Child-Friendly Content:** Stories are designed to be age-appropriate, positive, and engaging.

## 📖 How It Works

1. **Meet the Hero:** Create a child profile, with a photo if you like.
2. **Choose an Adventure:** Select a theme for the story.
3. **Enter the Story:** Discover a personalized adventure featuring the child.
4. **Make a Choice:** Decide what happens next when the story presents an opportunity.
5. **Discover the Ending:** Experience an ending shaped by the chosen path.
6. **Save the Adventure:** Revisit the completed story whenever you like.

After a story, you can say what the child thought of it. From that the app offers an idea for the next one.

## 🌈 Story Themes

Two themes are built in:

- 🌳 Magical Garden
- 🚀 Trip to the Moon

A parent can add more of their own.

## 💡 Philosophy

LittleTales is built around a few simple principles:

- **Imagination over screens:** Encourage children to explore stories and ideas.
- **Personalization:** Make every child feel like the hero.
- **Meaningful interaction:** Keep choices simple and engaging.
- **Positive storytelling:** Create reassuring and uplifting adventures.
- **Simplicity:** Make storytelling enjoyable without unnecessary complexity.

## 🛠️ Build and Run

These steps are for Ubuntu 24.04 on x86-64.

Install the packages:

```bash
sudo apt install build-essential cmake git libcurl4-openssl-dev libsqlite3-dev libopencv-dev qt6-base-dev qt6-declarative-dev qt6-multimedia-dev libqt6svg6 qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qtquick-layouts qml6-module-qtqml-workerscript qml6-module-qtquick-dialogs
```

Build, in the project folder. This needs the internet:

```bash
cmake -S . -B build -DLITTLETALES_QT=ON -DBUILD_TESTING=OFF
```

```bash
cmake --build build -j4 --target littletales_qt
```

Get a [Gemini API key](https://aistudio.google.com/apikey), then run:

```bash
export GEMINI_API_KEY="your-key"
```

```bash
./build/littletales_qt
```

### Ratings and suggestions

- A finished story can be rated "Loved it", "It was OK" or "Not really", at its end or from its menu. Stars and repeat readings count for less.
- Once a child has finished a story, Home offers an idea, such as "Magical Garden: a shy frog". **Write this** asks the writer for it; **Something else** offers another.
- What is learnt stays on your computer. Only the idea of a story you ask for is sent to the writer.
- For each story its theme, kind of problem, kind of friend, rating and reading count are kept, and no story text. **They stay after the story is deleted.** Deleting the profile, or all data, removes them.

### Photos and avatars

A parent may add a child's photo, in the profile or in Settings. This is optional. The app makes five avatars from it: Canvas, Ghibli, Manga, Doodle and Toybox. Swipe through them and press **Enter** or double click to use one, which is then shown with each chapter.

- The photo and avatars stay on your computer, in an `avatar` folder beside the saved stories. The photo is kept as you gave it, with any location data in it.
- On first run the app downloads the avatar models, about 34 MB.
- The middle square of the photo is used unless you move the circle with **Adjust**.
- Deleting the photo, the profile or all data removes the pictures.

### Listening to a story

A finished story can be read aloud. At its end, or with **Play** in the library, pick a tone: Cheerful, Warm or Bedtime. The audio is made in the background, and **Play** turns yellow when it is ready. On an older laptop a story takes about two minutes.

- While it reads, the sentence being spoken is highlighted and the text scrolls to keep it in view. Audio made by an earlier version plays without this.
- The first time, the app asks before downloading the voice, about 350 MB. About 800 MB of disk space is needed to unpack it.
- The voice runs on your computer. Story text is not sent anywhere to be read.
- The audio stays in a `narration` folder beside the saved stories. Deleting the story, the profile or all data removes it.
- To build the app without narration, add `-DLITTLETALES_NARRATION=OFF` to the first `cmake` command.

## 🚀 Project Status

LittleTales is a hobby project, for use at home, with a parent reading the stories aloud. Stories are in English. Status on 1 January 2027:

**Working**

- A desktop app for Linux.
- Several child profiles, built-in themes and a parent's own themes.
- Four-chapter stories with one choice, saved in a library to read again.
- Ratings, and a suggested story idea on Home.
- Photo avatars in five styles.
- Finished stories read aloud, in three tones.
- Token usage and estimated cost, for each story and in Settings.
- Each story is planned first, then checked by a Gemini decision model and rewritten if needed, up to three drafts. The writer is told about the child's earlier stories so that plots are not repeated.

**Still open**

- Suggestions have not yet been tried over weeks of real use.
- Possibly later: stories written each day without being asked for.
- What to show when the decision model is unavailable. Today the story is shown unchecked.

**Known limit**

- Similar plots can still come up, as no check looks for them.

## 🔮 What's Next?

The long-term vision includes:

- Recurring characters and story collections.
- Personalized illustrations.
- More imaginative storytelling experiences.

## ❤️ The Vision

We want to make storytelling a little more magical.

Not just stories children listen to, but stories they become part of.

**LittleTales — Your imagination. Your adventure. Your story.**
