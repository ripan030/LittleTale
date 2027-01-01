#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "narration/config.h"
#include "narration/speech_engine.h"
#include "narration/store.h"
#include "narration/worker.h"

namespace littletales::narration {

// Runs the function later on the thread the service lives on. Safe to call from
// any thread.
using Poster = std::function<void(std::function<void()>)>;

enum class RequestResult { Queued, AlreadyThere, NeedsModel, NotAccepted };

enum class AudioState { None, Waiting, Making, Ready, Failed };

enum class ModelState { Absent, Downloading, Failed, Installed };

struct Status {
    AudioState state = AudioState::None;
    std::string tone;
    int chaptersDone = 0;
    int chapters = 0;
    std::string error;
};

// All the rules of narration. Call it from one thread, the one the poster
// posts to.
class NarrationService {
public:
    using Listener = std::function<void()>;

    // Everything given must outlive this
    NarrationService(Config config, INarrationStore& store, ISpeechEngine& engine,
                     IVoiceModel& model, Poster post);

    // Called after anything changes
    void setListener(Listener listener) { listener_ = std::move(listener); }
    const Config& config() const { return config_; }

    // At start: drops what belongs to no live story, and goes on with the rest
    void reconcile(const std::vector<StoryId>& live);
    RequestResult request(const StoryText& story, const std::string& tone);
    // Of a failed story, with the same tone and settings
    bool retry(StoryId story);
    // Fetches the voice if it is not there. Also the way to try again.
    void downloadModel();
    ModelState modelState() const;
    int downloadPercent() const { return percent_; }

    // The tone asked for last, or the config's default
    std::string lastTone() const;
    Status status(StoryId story) const;
    // The chapter files and their text, if the story is ready
    std::vector<std::string> audio(StoryId story) const;
    std::vector<ChapterText> text(StoryId story) const;
    // When each sentence of a chapter, from 1, is heard. Empty if not known.
    std::vector<SentenceTime> times(StoryId story, int chapter) const;

    void removeStory(StoryId story);
    void removeChild(ChildId child);
    void removeAll();

private:
    void onDownloaded(bool ok, const std::string& error);
    std::string newJob();
    void submit(const Record& record);
    // The record, if this news is still about its current job
    std::optional<Record> current(StoryId story, const std::string& job) const;
    void onStarted(StoryId story, const std::string& job);
    void onProgress(StoryId story, const std::string& job, int done,
                    const std::vector<SentenceTime>& times);
    void onFinished(StoryId story, const std::string& job, bool ok, const std::string& error);
    void changed() const;

    const Config config_;
    INarrationStore& store_;
    IVoiceModel& model_;
    const Poster post_;
    Listener listener_;
    std::map<StoryId, int> done_;  // Chapters written by the job in hand
    std::uint64_t nextOrder_ = 1;
    bool downloading_ = false;
    bool downloadFailed_ = false;
    int percent_ = 0;
    // Gone with the service, so that news still on its way is dropped
    const std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    // Last: their threads end before the rest
    NarrationWorker worker_;
    std::jthread downloader_;
};

}  // namespace littletales::narration
