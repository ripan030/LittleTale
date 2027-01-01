#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "narration/speech_engine.h"

namespace littletales::narration {

struct Job {
    StoryId storyId = 0;
    std::string id;
    VoiceSettings voice;
    std::vector<ChapterText> chapters;
    std::vector<std::string> paths;  // One for each chapter
};

// Told on the worker's thread. A cancelled job reports nothing more.
struct WorkerEvents {
    std::function<void(StoryId, const std::string& job)> started;
    std::function<void(StoryId, const std::string& job, int chaptersDone,
                       const std::vector<SentenceTime>& times)>
        progress;  // `times` are of the chapter just done
    std::function<void(StoryId, const std::string& job, bool ok, const std::string& error)>
        finished;
};

// Makes audio for one job at a time, oldest first, on a thread of its own
class NarrationWorker {
public:
    // The engine must outlive this
    NarrationWorker(ISpeechEngine& engine, WorkerEvents events);
    // Stops the job in hand and drops the rest
    ~NarrationWorker();

    void enqueue(Job job);
    // None of these waits for the thread
    void cancel(StoryId story);
    void cancelAll();

private:
    void run(const std::stop_token& stop);
    void make(const Job& job, const std::stop_token& stop);

    ISpeechEngine& engine_;
    const WorkerEvents events_;
    std::mutex mutex_;  // Guards the three below
    std::condition_variable_any wake_;
    std::deque<Job> queue_;
    StoryId running_ = 0;
    std::stop_source cancel_;  // Of the job in hand
    std::jthread thread_;      // Last, so that it is joined first
};

}  // namespace littletales::narration
