#pragma once

#include <optional>
#include <string>
#include <vector>

#include "narration/types.h"

namespace littletales::narration {

// Keeps each story's record, text and audio. Used from one thread.
class INarrationStore {
public:
    virtual ~INarrationStore() = default;
    virtual std::vector<Record> records() const = 0;  // Damaged ones left out
    virtual std::optional<Record> load(StoryId story) const = 0;
    // The old record stays whole if this fails
    virtual bool save(const Record& record) = 0;
    virtual bool saveText(StoryId story, const std::vector<ChapterText>& chapters) = 0;
    virtual std::optional<std::vector<ChapterText>> loadText(StoryId story) const = 0;
    // Where a job writes its chapters; empty if it cannot be made
    virtual std::string makeJobFolder(StoryId story, const std::string& job) = 0;
    virtual std::string chapterPath(StoryId story, const std::string& job, int number) const = 0;
    virtual bool hasAudio(const Record& record) const = 0;  // Every chapter
    // When each sentence of a chapter, from 1, is heard. Missing or damaged
    // ones load as none.
    virtual bool saveTimes(StoryId story, const std::string& job, int number,
                           const std::vector<SentenceTime>& times) = 0;
    virtual std::vector<SentenceTime> loadTimes(StoryId story, const std::string& job,
                                                int number) const = 0;
    virtual void removeJob(StoryId story, const std::string& job) = 0;
    virtual void remove(StoryId story) = 0;
    virtual void removeAll() = 0;  // Every story and the last tone, not the model
    // The tone asked for last; empty if none
    virtual std::string lastTone() const = 0;
    virtual void saveLastTone(const std::string& tone) = 0;
    // Drops story folders without a readable record, and job folders no record names
    virtual void removeOrphans() = 0;
};

class FileNarrationStore final : public INarrationStore {
public:
    explicit FileNarrationStore(std::string folder) : folder_(std::move(folder)) {}

    std::vector<Record> records() const override;
    std::optional<Record> load(StoryId story) const override;
    bool save(const Record& record) override;
    bool saveText(StoryId story, const std::vector<ChapterText>& chapters) override;
    std::optional<std::vector<ChapterText>> loadText(StoryId story) const override;
    std::string makeJobFolder(StoryId story, const std::string& job) override;
    std::string chapterPath(StoryId story, const std::string& job, int number) const override;
    bool hasAudio(const Record& record) const override;
    bool saveTimes(StoryId story, const std::string& job, int number,
                   const std::vector<SentenceTime>& times) override;
    std::vector<SentenceTime> loadTimes(StoryId story, const std::string& job,
                                        int number) const override;
    void removeJob(StoryId story, const std::string& job) override;
    void remove(StoryId story) override;
    void removeAll() override;
    std::string lastTone() const override;
    void saveLastTone(const std::string& tone) override;
    void removeOrphans() override;

private:
    std::string storyFolder(StoryId story) const;
    std::string timesPath(StoryId story, const std::string& job, int number) const;

    const std::string folder_;
};

}  // namespace littletales::narration
