#pragma once

#include "llm_provider.h"
#include <chrono>
#include <string>

namespace littletales {

class DummyLLMProvider : public ILLMProvider {
public:
    // Each reply takes `delay`, to try out a UI without a real model
    explicit DummyLLMProvider(std::chrono::milliseconds delay = {}) : delay_(delay) {}

    std::string modelName() const override { return "dummy-mock-v1"; }

    LLMResponse generate(
        const std::string& prompt,
        GenerationStage stage,
        const RequestControl& control = {}) override {
        if (control.waitFor(delay_)) {
            return cancelledResponse(modelName());
        }
        if (control.expired()) {
            return tooSlowResponse(modelName());
        }

        LLMResponse response;
        response.success = true;
        response.model_name = modelName();
        response.usage = {{modelName(), 250, 0, 420, 0}};
        response.latency_ms = 12;

        if (stage == GenerationStage::STAGE_1_INTRO) {
            response.raw_json_text = getStage1Json();
        } else {
            bool is_choice_b = (prompt.find("Choice B:") != std::string::npos);
            response.raw_json_text = is_choice_b ? getStage2ChoiceBJson() : getStage2ChoiceAJson();
        }

        return response;
    }

private:
    const std::chrono::milliseconds delay_;

    static std::string getStage1Json() {
        return R"({
          "plan": {
            "already_told": "None yet.",
            "problem_kind": "finding",
            "friend_kind": "squirrel",
            "problem": "Pip wants a bedtime surprise but does not know the way.",
            "cause": "The path splits in two.",
            "first_try": "Tanaya walks with Pip along the path.",
            "why_it_fails": "The path does not say which way to go.",
            "fix_a": "Follow the silver stones to the river.",
            "fix_b": "Follow the moss to the sleeping tree."
          },
          "title": "Tanaya and the Glowing Acorn",
          "characters": [
            { "name": "Tanaya", "description": "A curious five-year-old explorer." },
            { "name": "Pip", "description": "A friendly little squirrel with a golden tail." }
          ],
          "chapters": [
            {
              "chapter_number": 1,
              "title": "The Whispering Trees",
              "paragraphs": ["Tanaya stepped onto the soft mossy path of the Whispering Woods as the sun painted the sky pink.",
                             "Suddenly, Pip the squirrel hopped down from an oak branch with a cheerful twitch of a golden tail.",
                             "Together, they set off to find a gentle bedtime surprise before the moon rose high."]
            },
            {
              "chapter_number": 2,
              "title": "The Fork in the Path",
              "paragraphs": ["Under twinkling fireflies, the trail split into two magical paths.",
                             "To the left, silver stones led toward a glowing river where sleepy fish blew bubbles.",
                             "To the right, velvet moss climbed up toward a giant sleeping tree hung with warm lanterns."]
            }
          ],
          "interaction": {
            "question": "Which magical path should Tanaya and Pip explore next?",
            "choices": [
              {
                "id": "A",
                "text": "Follow the silver stone path to the whispering river.",
                "picture": "boat",
                "branch_outline": {
                  "events": [
                    "Tanaya and Pip skip down the silver stones toward the glowing river.",
                    "They meet a friendly singing frog who teaches them a water lullaby.",
                    "They float on a giant lily pad boat under the starlit sky."
                  ],
                  "ending_direction": "A peaceful rest by the gentle river."
                }
              },
              {
                "id": "B",
                "text": "Follow the mossy path to the giant sleeping tree.",
                "picture": "look",
                "branch_outline": {
                  "events": [
                    "Tanaya and Pip climb the soft mossy hill to the giant sleeping tree.",
                    "They meet a wise old owl who shares sweet dreams in a glowing teacup.",
                    "They curl up on giant cloud pillows to watch the stars twinkle."
                  ],
                  "ending_direction": "A cozy slumber in the branches of the friendly tree."
                }
              }
            ]
          },
          "story_summary": "Tanaya and Pip enter the Whispering Woods and reach a fork leading to a glowing river or a giant sleeping tree.",
          "story_state": {
            "location": "Fork in the path",
            "characters_present": ["Tanaya", "Pip"],
            "important_events": ["Tanaya met Pip", "Reached the fork in the path"]
          }
        })";
    }

    static std::string getStage2ChoiceAJson() {
        return R"({
          "plan": {
            "problem": "Pip wants a bedtime surprise.",
            "how_it_is_solved": "The chosen path leads to one.",
            "chapter_3": "They follow the path and meet someone kind.",
            "chapter_4": "They find the surprise and grow sleepy."
          },
          "chapters": [
            {
              "chapter_number": 3,
              "title": "The Singing Frog",
              "paragraphs": ["Tanaya and Pip skipped down the shiny silver stones to the water's edge.",
                             "A friendly green frog sitting on a smooth pebble greeted them with a soft, musical croak.",
                             "The frog taught Tanaya and Pip a gentle water lullaby that made the river sparkle."]
            },
            {
              "chapter_number": 4,
              "title": "The Lily Pad Boat",
              "paragraphs": ["Next, they stepped onto a giant, soft lily pad that floated smoothly across the calm water.",
                             "The stars twinkled above like tiny nightlights as the gentle waves rocked them toward home.",
                             "Tanaya yawned happily, feeling warm, safe, and ready for sleep."]
            }
          ],
          "story_summary": "Tanaya and Pip followed the silver stones to the river, sang with a friendly frog, and floated peacefully under the stars.",
          "story_state": {
            "location": "Whispering River",
            "characters_present": ["Tanaya", "Pip", "Singing Frog"],
            "selected_path": "A",
            "important_events": ["Learned water lullaby", "Floated on lily pad boat"]
          },
          "ending": {
            "type": "positive",
            "description": "Tanaya drifted off to a peaceful sleep listening to the gentle song of the river."
          }
        })";
    }

    static std::string getStage2ChoiceBJson() {
        return R"({
          "plan": {
            "problem": "Pip wants a bedtime surprise.",
            "how_it_is_solved": "The chosen path leads to one.",
            "chapter_3": "They follow the path and meet someone kind.",
            "chapter_4": "They find the surprise and grow sleepy."
          },
          "chapters": [
            {
              "chapter_number": 3,
              "title": "The Wise Owl's Teacup",
              "paragraphs": ["Tanaya and Pip climbed the soft velvet moss up to the giant sleeping tree.",
                             "A wise old owl blinked kindly from a low branch and offered them warm chamomile mist in a glowing acorn teacup.",
                             "One sip filled Tanaya with cozy, sleepy warmth."]
            },
            {
              "chapter_number": 4,
              "title": "Pillows in the Clouds",
              "paragraphs": ["Beneath the glowing lanterns, Tanaya and Pip curled up on giant, fluffy cloud pillows.",
                             "They watched shooting stars streak across the quiet night sky while the leaves whispered goodnight.",
                             "Tanaya smiled as her eyes gently closed."]
            }
          ],
          "story_summary": "Tanaya and Pip climbed to the giant sleeping tree, met a wise owl, and rested on fluffy cloud pillows under the stars.",
          "story_state": {
            "location": "Giant Sleeping Tree",
            "characters_present": ["Tanaya", "Pip", "Wise Owl"],
            "selected_path": "B",
            "important_events": ["Drank from glowing teacup", "Rested on cloud pillows"]
          },
          "ending": {
            "type": "positive",
            "description": "Tanaya fell into a cozy, cloud-soft slumber beneath the friendly branches."
          }
        })";
    }
};

} // namespace littletales
