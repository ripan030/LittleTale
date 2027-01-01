#include "narration/worker.h"

#include <exception>

namespace littletales::narration {

NarrationWorker::NarrationWorker(ISpeechEngine& engine, WorkerEvents events)
    : engine_(engine),
      events_(std::move(events)),
      thread_([this](const std::stop_token& stop) { run(stop); }) {}

NarrationWorker::~NarrationWorker() {
    thread_.request_stop();
    cancelAll();
}

void NarrationWorker::enqueue(Job job) {
    {
        std::lock_guard lock(mutex_);
        queue_.push_back(std::move(job));
    }
    wake_.notify_one();
}

void NarrationWorker::cancel(StoryId story) {
    std::lock_guard lock(mutex_);
    std::erase_if(queue_, [story](const Job& job) { return job.storyId == story; });
    if (running_ == story) cancel_.request_stop();
}

void NarrationWorker::cancelAll() {
    std::lock_guard lock(mutex_);
    queue_.clear();
    if (running_ != 0) cancel_.request_stop();
}

void NarrationWorker::run(const std::stop_token& stop) {
    while (!stop.stop_requested()) {
        Job job;
        std::stop_token cancelled;
        {
            std::unique_lock lock(mutex_);
            if (queue_.empty()) {
                // The model is large: kept only while there is work
                lock.unlock();
                engine_.unload();
                lock.lock();
                wake_.wait(lock, stop, [this] { return !queue_.empty(); });
                if (stop.stop_requested()) return;
            }
            job = std::move(queue_.front());
            queue_.pop_front();
            running_ = job.storyId;
            cancel_ = {};
            cancelled = cancel_.get_token();
        }
        make(job, cancelled);
        std::lock_guard lock(mutex_);
        running_ = 0;
    }
}

void NarrationWorker::make(const Job& job, const std::stop_token& stop) {
    events_.started(job.storyId, job.id);
    std::string error;
    bool ok = false;
    try {
        ok = engine_.load(job.voice.threads, error);
        for (std::size_t i = 0; ok && i < job.chapters.size(); ++i) {
            std::vector<SentenceTime> times;
            ok = !stop.stop_requested() && engine_.synthesize(job.chapters[i], job.voice,
                                                              job.paths[i], stop, times, error);
            if (ok) events_.progress(job.storyId, job.id, static_cast<int>(i) + 1, times);
        }
    } catch (const std::exception& e) {
        ok = false;
        error = e.what();
    }
    if (!stop.stop_requested()) events_.finished(job.storyId, job.id, ok, error);
}

}  // namespace littletales::narration
