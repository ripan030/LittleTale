#include "narration/service.h"

#include <algorithm>
#include <chrono>
#include <set>

namespace littletales::narration {

namespace {

// Hands the worker's news to the service's thread
WorkerEvents eventsVia(const Poster& post, std::weak_ptr<int> alive,
                       std::function<void(StoryId, std::string)> started,
                       std::function<void(StoryId, std::string, int, std::vector<SentenceTime>)> progress,
                       std::function<void(StoryId, std::string, bool, std::string)> finished) {
    const auto send = [post, alive](std::function<void()> news) {
        post([alive, news = std::move(news)] {
            if (!alive.expired()) news();
        });
    };
    return {
        [send, started](StoryId s, const std::string& j) { send([=] { started(s, j); }); },
        [send, progress](StoryId s, const std::string& j, int n,
                         const std::vector<SentenceTime>& times) {
            send([=] { progress(s, j, n, times); });
        },
        [send, finished](StoryId s, const std::string& j, bool ok, const std::string& e) {
            send([=] { finished(s, j, ok, e); });
        }};
}

}  // namespace

NarrationService::NarrationService(Config config, INarrationStore& store, ISpeechEngine& engine,
                                   IVoiceModel& model, Poster post)
    : config_(std::move(config)),
      store_(store),
      model_(model),
      post_(std::move(post)),
      worker_(engine,
              eventsVia(
                  post_, alive_,
                  [this](StoryId s, const std::string& j) { onStarted(s, j); },
                  [this](StoryId s, const std::string& j, int n, const std::vector<SentenceTime>& times) {
                      onProgress(s, j, n, times);
                  },
                  [this](StoryId s, const std::string& j, bool ok, const std::string& e) {
                      onFinished(s, j, ok, e);
                  })) {
    for (const Record& record : store_.records()) {
        nextOrder_ = std::max(nextOrder_, record.order + 1);
    }
}

void NarrationService::changed() const {
    if (listener_) listener_();
}

std::string NarrationService::newJob() {
    const auto now = std::chrono::system_clock::now().time_since_epoch().count();
    return "j" + std::to_string(now) + "-" + std::to_string(nextOrder_);
}

void NarrationService::submit(const Record& record) {
    if (!model_.installed()) return;  // Waits for the download
    const auto chapters = store_.loadText(record.storyId);
    const bool folder = !store_.makeJobFolder(record.storyId, record.job).empty();
    if (!chapters || static_cast<int>(chapters->size()) != record.chapters || !folder) {
        Record failed = record;
        failed.state = JobState::Failed;
        failed.error = "The story could not be prepared.";
        store_.save(failed);
        return;
    }
    Job job{record.storyId, record.job, record.voice, *chapters, {}};
    for (int n = 1; n <= record.chapters; ++n) {
        job.paths.push_back(store_.chapterPath(record.storyId, record.job, n));
    }
    worker_.enqueue(std::move(job));
}

void NarrationService::reconcile(const std::vector<StoryId>& live) {
    worker_.cancelAll();
    done_.clear();
    const std::set<StoryId> keep(live.begin(), live.end());
    for (const Record& record : store_.records()) {
        if (!keep.count(record.storyId)) store_.remove(record.storyId);
    }
    store_.removeOrphans();

    auto records = store_.records();
    std::sort(records.begin(), records.end(),
              [](const Record& a, const Record& b) { return a.order < b.order; });
    for (Record& record : records) {
        if (record.state != JobState::Queued && record.state != JobState::Making) continue;
        // From chapter 1, into a folder with nothing half-written in it
        store_.removeJob(record.storyId, record.job);
        record.state = JobState::Queued;
        store_.save(record);
        submit(record);
    }
    changed();
}

std::string NarrationService::lastTone() const {
    const std::string saved = store_.lastTone();
    return config_.tone(saved) ? saved : config_.defaultTone;
}

RequestResult NarrationService::request(const StoryText& story, const std::string& toneId) {
    const Tone* tone = config_.tone(toneId);
    if (!tone || !story.finished || story.storyId <= 0 || story.chapters.empty()) {
        return RequestResult::NotAccepted;
    }
    if (const auto old = store_.load(story.storyId)) {
        // One audio for each story. A failed one, or one whose files are gone,
        // is made again.
        if (old->state == JobState::Queued || old->state == JobState::Making ||
            (old->state == JobState::Ready && store_.hasAudio(*old))) {
            return RequestResult::AlreadyThere;
        }
    }
    // While it is on its way, requests wait for it
    if (!model_.installed() && !downloading_) return RequestResult::NeedsModel;

    store_.remove(story.storyId);
    Record record;
    record.storyId = story.storyId;
    record.childId = story.childId;
    record.tone = tone->id;
    record.voice = config_.voiceFor(*tone);
    record.job = newJob();
    record.chapters = static_cast<int>(story.chapters.size());
    record.order = nextOrder_++;
    if (!store_.saveText(story.storyId, story.chapters) || !store_.save(record)) {
        store_.remove(story.storyId);
        return RequestResult::NotAccepted;
    }
    store_.saveLastTone(tone->id);
    submit(record);
    changed();
    return RequestResult::Queued;
}

bool NarrationService::retry(StoryId story) {
    auto record = store_.load(story);
    if (!record || record->state != JobState::Failed || !model_.installed()) return false;
    store_.removeJob(story, record->job);
    record->state = JobState::Queued;
    record->error.clear();
    record->job = newJob();
    record->order = nextOrder_++;
    if (!store_.save(*record)) return false;
    submit(*record);
    changed();
    return true;
}

void NarrationService::downloadModel() {
    if (downloading_ || model_.installed()) return;
    downloading_ = true;
    downloadFailed_ = false;
    percent_ = 0;
    changed();
    downloader_ = std::jthread([this, post = post_,
                                alive = std::weak_ptr<int>(alive_)](const std::stop_token& stop) {
        const auto send = [&](std::function<void()> news) {
            post([alive, news = std::move(news)] {
                if (!alive.expired()) news();
            });
        };
        std::string error;
        bool ok = false;
        try {
            ok = model_.download(
                [&](int percent) {
                    send([this, percent] {
                        percent_ = percent;
                        changed();
                    });
                },
                stop, error);
        } catch (const std::exception& e) {
            error = e.what();
        }
        send([this, ok, error] { onDownloaded(ok, error); });
    });
}

void NarrationService::onDownloaded(bool ok, const std::string&) {
    downloading_ = false;
    downloadFailed_ = !ok;
    if (ok) {
        // Nothing has run without the model, so this only starts what waited
        std::vector<StoryId> all;
        for (const Record& record : store_.records()) all.push_back(record.storyId);
        reconcile(all);
    } else {
        changed();
    }
}

ModelState NarrationService::modelState() const {
    if (downloading_) return ModelState::Downloading;
    if (model_.installed()) return ModelState::Installed;
    return downloadFailed_ ? ModelState::Failed : ModelState::Absent;
}

Status NarrationService::status(StoryId story) const {
    const auto record = store_.load(story);
    if (!record) return {};
    Status status{AudioState::None, record->tone, 0, record->chapters, record->error};
    switch (record->state) {
        case JobState::Queued: status.state = AudioState::Waiting; break;
        case JobState::Making: {
            status.state = AudioState::Making;
            const auto done = done_.find(story);
            if (done != done_.end()) status.chaptersDone = done->second;
            break;
        }
        case JobState::Ready:
            if (!store_.hasAudio(*record)) return {};
            status.state = AudioState::Ready;
            status.chaptersDone = record->chapters;
            break;
        case JobState::Failed: status.state = AudioState::Failed; break;
    }
    return status;
}

std::vector<std::string> NarrationService::audio(StoryId story) const {
    if (status(story).state != AudioState::Ready) return {};
    const auto record = store_.load(story);
    std::vector<std::string> paths;
    for (int n = 1; n <= record->chapters; ++n) {
        paths.push_back(store_.chapterPath(story, record->job, n));
    }
    return paths;
}

std::vector<SentenceTime> NarrationService::times(StoryId story, int chapter) const {
    if (status(story).state != AudioState::Ready) return {};
    const auto record = store_.load(story);
    return store_.loadTimes(story, record->job, chapter);
}

std::vector<ChapterText> NarrationService::text(StoryId story) const {
    return store_.loadText(story).value_or(std::vector<ChapterText>{});
}

void NarrationService::removeStory(StoryId story) {
    worker_.cancel(story);
    done_.erase(story);
    store_.remove(story);
    changed();
}

void NarrationService::removeChild(ChildId child) {
    for (const Record& record : store_.records()) {
        if (record.childId == child) removeStory(record.storyId);
    }
}

void NarrationService::removeAll() {
    worker_.cancelAll();
    done_.clear();
    store_.removeAll();
    changed();
}

std::optional<Record> NarrationService::current(StoryId story, const std::string& job) const {
    auto record = store_.load(story);
    if (!record || record->job != job) return std::nullopt;
    return record;
}

void NarrationService::onStarted(StoryId story, const std::string& job) {
    auto record = current(story, job);
    if (!record) return;
    record->state = JobState::Making;
    done_[story] = 0;
    store_.save(*record);
    changed();
}

void NarrationService::onProgress(StoryId story, const std::string& job, int done,
                                  const std::vector<SentenceTime>& times) {
    if (!current(story, job)) return;
    // Without them the chapter still plays, only without highlighting
    store_.saveTimes(story, job, done, times);
    done_[story] = done;
    changed();
}

void NarrationService::onFinished(StoryId story, const std::string& job, bool ok,
                                  const std::string& error) {
    auto record = current(story, job);
    if (!record) return;
    done_.erase(story);
    if (ok && store_.hasAudio(*record)) {
        record->state = JobState::Ready;
        record->error.clear();
    } else {
        record->state = JobState::Failed;
        record->error = error.empty() ? "The audio was not written." : error;
        store_.removeJob(story, job);
    }
    store_.save(*record);
    changed();
}

}  // namespace littletales::narration
