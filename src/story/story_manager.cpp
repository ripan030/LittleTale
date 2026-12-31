#include "story/story_manager.h"

#include <algorithm>
#include <cstdio>
#include <optional>

#include "recommend/wording.h"
#include "theme/theme_catalog.h"

namespace littletales {

namespace {

StoryResult errorResult(StoryError error, std::string message, int64_t story_id = 0) {
    StoryResult result;
    result.error = error;
    result.message = std::move(message);
    result.story_id = story_id;
    return result;
}

StoryError storyError(LLMErrorKind kind) {
    switch (kind) {
        case LLMErrorKind::Blocked:     return StoryError::Blocked;
        case LLMErrorKind::Offline:     return StoryError::Offline;
        case LLMErrorKind::TooSlow:     return StoryError::TooSlow;
        case LLMErrorKind::RateLimited: return StoryError::RateLimited;
        case LLMErrorKind::KeyRejected: return StoryError::KeyRejected;
        case LLMErrorKind::Cancelled:   return StoryError::Cancelled;
        default:                        return StoryError::GenerationFailed;
    }
}

// The saved story as it would be with this draft in it
Story withDraft(Story story, const Stage1Payload& payload) {
    story.title = payload.title;
    story.chapters = payload.chapters;
    story.interaction = payload.interaction;
    return story;
}

Story withDraft(Story story, const Stage2Payload& payload) {
    story.chapters.insert(story.chapters.end(), payload.chapters.begin(), payload.chapters.end());
    return story;
}

}  // namespace

StoryManager::StoryManager(IStoryRepository& repository,
                           ILLMProvider& llm,
                           const IStoryValidator& validator,
                           const PromptBuilder& prompts,
                           const StoryConfig& config,
                           scoring::IStoryJudge* judge,
                           scoring::ScoringConfig scoring)
    : repository_(repository), llm_(llm), validator_(validator),
      prompts_(prompts), config_(config), judge_(judge), scoring_(std::move(scoring)) {}

template <typename Payload, typename Validate>
StoryError StoryManager::writeStage(const std::string& prompt, GenerationStage stage,
                                    const Story& saved, const ChildProfile& profile,
                                    const RequestControl& control, Validate validate,
                                    Payload& payload, std::string& model, std::string& message) {
    const bool judging = judge_ && scoring_.enabled;
    const int max_drafts = judging ? scoring_.max_drafts : kUnjudgedAttempts;
    const int number = stage == GenerationStage::STAGE_1_INTRO ? 1 : 2;
    const std::string where = "stage " + std::to_string(number);
    const scoring::Rubric rubric =
        scoring::configuredRubric(number, profile.language, profile.age, scoring_);
    const auto note = [&](const std::string& line, const std::string& details = "") {
        if (judging) judge_->note(where + line, details);
    };

    struct Draft {
        Payload payload;
        std::string model;
        std::string json;  // As the writer replied
        scoring::Assessment assessment;
        int number = 0;
    };
    std::optional<Draft> best;  // The best that may be shown
    bool best_is_stuck = false;  // Revising it did not help
    bool blocked_any = false;
    std::vector<std::string> last_fixes;  // For the last draft judged
    std::string summary;                  // A line for each draft judged

    for (int draft = 1; draft <= max_drafts; ++draft) {
        const std::string which = ", draft " + std::to_string(draft);
        if (best && control.remaining() < scoring_.min_time_for_new_draft) {
            note(": no time for another draft");
            break;
        }

        // Revises the best draft for as long as that mends something, and
        // otherwise starts afresh. A blocked draft is never handed back.
        const bool revising = best && !best_is_stuck;
        std::string request;
        if (revising) {
            request = scoring::reviseRequest(best->json, best->assessment.fixes);
            note(which + " revises draft " + std::to_string(best->number));
            best_is_stuck = true;  // Until the revision turns out better
        } else if (draft > 1) {
            request = scoring::freshRequest(last_fixes);
            note(which + " starts afresh");
        }

        // The provider already repeats calls that fail
        const LLMResponse response = llm_.generate(prompt + request, stage, control);
        // Saved before the reply is looked at: a useless one is paid for too.
        // A record that cannot be saved is let go, so that the story goes on.
        const auto spend = [&](UsageRole role, const ModelUsage& tokens) {
            repository_.recordUsage({saved.story_id, number, draft, role, tokens});
        };
        for (const auto& tokens : response.usage) spend(UsageRole::Writer, tokens);
        if (!response.success) {
            // An earlier draft is better than none
            if (best && response.error_kind != LLMErrorKind::Cancelled) break;
            message = response.error_message;
            return storyError(response.error_kind);
        }
        auto validated = validate(response.raw_json_text);
        if (!validated.ok) {
            message = validated.message;
            note(which + " is not usable: " + message);
            continue;
        }

        Draft current;
        current.payload = std::move(validated.value);
        current.model = response.model_name;
        current.json = response.raw_json_text;
        current.number = draft;
        if (!judging) {
            payload = std::move(current.payload);
            model = current.model;
            return StoryError::None;
        }

        const Story story = withDraft(saved, current.payload);
        const scoring::CodeChecks checks =
            scoring::checkStory(story, number, config_.getStoryRecipe());
        const scoring::JudgeReply reply = judge_->judge(
            {scoring::judgeInput(story, profile, number), rubric, number, draft}, control);
        if (reply.usage) spend(UsageRole::Judge, *reply.usage);
        if (control.cancelled()) {
            message = "Cancelled.";
            return StoryError::Cancelled;
        }
        if (!reply.judgement) {
            note(which + " not judged: " + reply.error, scoring::styleReport(checks));
            // Shown as it is, unless there is a judged draft to prefer, or an
            // earlier one was blocked and this one cannot be cleared
            if (!best && !blocked_any) {
                payload = std::move(current.payload);
                model = current.model;
                return StoryError::None;
            }
            break;
        }

        current.assessment = scoring::assess(*reply.judgement, rubric, scoring_);
        const scoring::Assessment& result = current.assessment;
        std::string gates;
        for (const auto& gate : result.failed_gates) gates += " " + gate;
        char score[32];
        std::snprintf(score, sizeof score, " score %.1f", result.score);
        const std::string outcome =
            (result.blocked ? " blocked" : result.passes() ? " passes" : " wants a rewrite") +
            std::string(", failed gates:") + (gates.empty() ? " none" : gates) + "," + score;
        summary += "  draft " + std::to_string(draft) + outcome + "\n";
        note(which + outcome,
             scoring::draftReport(*reply.judgement, result, rubric, checks, scoring_));

        const bool passes = result.passes();
        last_fixes = result.fixes;
        if (result.blocked) {
            blocked_any = true;
        } else if (!best || scoring::isBetter(result, best->assessment)) {
            // A higher score alone does not make another revision worthwhile
            if (!best || result.failed_gates.size() < best->assessment.failed_gates.size()) {
                best_is_stuck = false;
            }
            best = std::move(current);
        }
        if (passes) break;
    }

    if (!best) {
        if (blocked_any) message = "No draft passed the safety checks.";
        return StoryError::GenerationFailed;
    }
    note(": keeping draft " + std::to_string(best->number),
         summary + "Kept by: not blocked, then fewest failed gates, then score\n");
    payload = std::move(best->payload);
    model = best->model;
    return StoryError::None;
}

StoryResult StoryManager::startStory(int64_t child_id, const std::string& theme_id,
                                     const RequestControl& control) {
    return startStory(child_id, StoryRequest{theme_id, {}, false}, control);
}

StoryResult StoryManager::startStory(int64_t child_id, const StoryRequest& request,
                                     const RequestControl& control) {
    const std::string& theme_id = request.theme_id;
    const auto profile = repository_.getChildProfile(child_id);
    if (!profile.ok) {
        return errorResult(StoryError::StorageError, profile.message);
    }
    if (!profile.value) {
        return errorResult(StoryError::ProfileNotFound, "Child profile not found.");
    }
    if (!findTheme(config_, repository_, theme_id, false)) {
        return errorResult(StoryError::ThemeNotFound, "Theme not found: " + theme_id);
    }

    DraftOrigin origin;
    if (request.idea) {
        origin = {"suggestion", request.idea->problem, request.idea->friend_kind,
                  request.explored};
    }
    const auto draft = repository_.createDraftStory(
        child_id, theme_id, llm_.modelName(), prompts_.getVersion(), origin);
    if (!draft.ok) {
        return errorResult(StoryError::StorageError, draft.message);
    }
    // A new draft is handled exactly like a resumed one
    return resumeStory(draft.value, control);
}

StoryResult StoryManager::chooseBranch(int64_t story_id, const std::string& choice_id,
                                       const RequestControl& control) {
    const auto chosen = repository_.commitChoiceSelection(story_id, choice_id);
    if (!chosen.ok) {
        switch (chosen.error) {
            case RepoError::NotFound:
                return errorResult(StoryError::StoryNotFound, "Story not found.", story_id);
            case RepoError::ConstraintViolation:
                return errorResult(StoryError::InvalidChoice, "Unknown choice: " + choice_id, story_id);
            case RepoError::InvalidState:
                return errorResult(StoryError::InvalidState, "Story is not waiting for a choice.", story_id);
            default:
                return errorResult(StoryError::StorageError, chosen.message, story_id);
        }
    }

    const StoryResult saved = load(story_id);
    return saved.ok() ? runStage2(saved.story, control) : saved;
}

StoryResult StoryManager::resumeStory(int64_t story_id, const RequestControl& control) {
    StoryResult saved = load(story_id);
    if (!saved.ok()) {
        return saved;
    }

    switch (saved.story.status) {
        case StoryStatus::WAITING_FOR_CHOICE:
        case StoryStatus::COMPLETED:
            return saved;
        case StoryStatus::DRAFT:
            return runStage1(saved.story, control);
        case StoryStatus::STAGE2_GENERATING:
            return runStage2(saved.story, control);
        case StoryStatus::BLOCKED:
            return errorResult(StoryError::Blocked, saved.story.last_error, story_id);
        case StoryStatus::FAILED:
            if (!repository_.retryStory(story_id).ok) {
                break;
            }
            return saved.story.selected_choice_id ? runStage2(saved.story, control)
                                                  : runStage1(saved.story, control);
    }
    return errorResult(StoryError::StorageError, "Could not retry the story.", story_id);
}

std::vector<std::string> StoryManager::earlierStories(const Story& story) const {
    std::vector<StorySummary> found;
    for (const auto& list : {repository_.getCompletedStoriesByChild(story.child_id),
                             repository_.getRecoverableStories(story.child_id)}) {
        for (const auto& other : list.value) {
            if (other.id != story.story_id && other.theme == story.theme_id &&
                !other.summary.empty()) {
                found.push_back(other);
            }
        }
    }
    std::sort(found.begin(), found.end(),
              [](const StorySummary& a, const StorySummary& b) { return a.id > b.id; });
    if (found.size() > kEarlierStories) {
        found.resize(kEarlierStories);
    }

    std::vector<std::string> summaries;
    for (auto& other : found) {
        summaries.push_back(std::move(other.summary));
    }
    return summaries;
}

StoryResult StoryManager::runStage1(const Story& story, const RequestControl& control) {
    const int64_t id = story.story_id;
    const auto profile = repository_.getChildProfile(story.child_id);
    if (!profile.ok || !profile.value) {
        return fail(id, StoryError::ProfileNotFound, "Child profile not found.");
    }
    const auto theme = findTheme(config_, repository_, story.theme_id, true);
    if (!theme) {
        return fail(id, StoryError::ThemeNotFound, "Theme not found: " + story.theme_id);
    }

    // An idea was saved with the draft, so that a resumed story keeps it
    std::string idea;
    const auto features = repository_.getFeatures(id);
    if (features.ok && features.value) {
        idea = recommender::ideaSection(features.value->suggested_problem,
                                        features.value->suggested_friend);
    }

    Stage1Payload payload;
    std::string model;
    std::string message;
    const StoryError error = writeStage(
        prompts_.buildStage1Prompt(*profile.value, *theme, earlierStories(story), idea),
        GenerationStage::STAGE_1_INTRO,
        story, *profile.value, control,
        [this](const std::string& json) { return validator_.validateStage1(json); },
        payload, model, message);
    if (error != StoryError::None) {
        return fail(id, error, message);
    }

    const auto committed = repository_.commitStage1(id, payload, model);
    if (!committed.ok) {
        return errorResult(StoryError::StorageError, committed.message, id);
    }
    return load(id);
}

StoryResult StoryManager::runStage2(const Story& story, const RequestControl& control) {
    const int64_t id = story.story_id;
    const auto profile = repository_.getChildProfile(story.child_id);
    if (!profile.ok || !profile.value) {
        return fail(id, StoryError::ProfileNotFound, "Child profile not found.");
    }

    const auto theme = findTheme(config_, repository_, story.theme_id, true);
    if (!theme) {
        return fail(id, StoryError::ThemeNotFound, "Theme not found: " + story.theme_id);
    }
    if (!story.selectedChoice()) {
        return fail(id, StoryError::StorageError, "Saved story has no usable choice.");
    }

    Stage2Payload payload;
    std::string model;
    std::string message;
    const StoryError error = writeStage(
        prompts_.buildStage2Prompt(*profile.value, *theme, story),
        GenerationStage::STAGE_2_CONTINUATION, story, *profile.value, control,
        [this](const std::string& json) { return validator_.validateStage2(json); },
        payload, model, message);
    if (error != StoryError::None) {
        return fail(id, error, message);
    }

    const auto committed = repository_.commitStage2(id, payload, model);
    if (!committed.ok) {
        return errorResult(StoryError::StorageError, committed.message, id);
    }
    return load(id);
}

StoryResult StoryManager::fail(int64_t story_id, StoryError error, const std::string& message) {
    // Giving up is not a failure of the story
    if (error == StoryError::Cancelled) {
        return errorResult(error, message, story_id);
    }
    // The original error matters more than a failure to record it
    if (error == StoryError::Blocked) {
        repository_.recordBlocked(story_id, message);
    } else {
        repository_.recordFailure(story_id, message);
    }
    return errorResult(error, message, story_id);
}

StoryResult StoryManager::load(int64_t story_id) const {
    auto found = repository_.getStoryById(story_id);
    if (!found.ok) {
        return errorResult(StoryError::StorageError, found.message, story_id);
    }
    if (!found.value) {
        return errorResult(StoryError::StoryNotFound, "Story not found.", story_id);
    }

    StoryResult result;
    result.story_id = story_id;
    result.story = std::move(*found.value);
    return result;
}

}  // namespace littletales
