#pragma once

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "narration/sentences.h"
#include "narration/service.h"

namespace littletales::narration {

// Writes the text as the "audio". With `hold` set it waits, as a slow engine
// would, until released or told to stop.
class FakeEngine final : public ISpeechEngine {
public:
    bool load(int, std::string& error) override {
        std::lock_guard lock(mutex_);
        if (failLoad) error = "No engine.";
        else loaded_ = true;
        return !failLoad;
    }
    void unload() override {
        std::lock_guard lock(mutex_);
        loaded_ = false;
    }
    bool synthesize(const ChapterText& chapter, const VoiceSettings& voice, const std::string& path,
                    const std::stop_token& stop, std::vector<SentenceTime>& times,
                    std::string& error) override {
        std::unique_lock lock(mutex_);
        made_.push_back(chapter.title);
        voices_.push_back(voice);
        changed_.notify_all();
        changed_.wait(lock, stop, [this] { return !hold_; });
        if (stop.stop_requested()) return false;
        if (chapter.title == failOn) {
            error = "Could not speak.";
            return false;
        }
        std::ofstream(path) << chapter.title;
        // The title takes the first second, and each sentence the next
        std::int64_t at = 1000;
        for (std::size_t p = 0; p < chapter.paragraphs.size(); ++p) {
            const auto parts = sentences(chapter.paragraphs[p]);
            for (std::size_t n = 0; n < parts.size(); ++n, at += 1000) {
                times.push_back({static_cast<int>(p), static_cast<int>(n), at, at + 1000});
            }
        }
        return true;
    }

    void hold(bool on) {
        std::lock_guard lock(mutex_);
        hold_ = on;
        changed_.notify_all();
    }
    // Waits until this many chapters have been begun
    bool began(std::size_t count) {
        std::unique_lock lock(mutex_);
        return changed_.wait_for(lock, std::stop_token{}, std::chrono::seconds(5),
                                 [&] { return made_.size() >= count; });
    }
    std::vector<std::string> made() {
        std::lock_guard lock(mutex_);
        return made_;
    }
    std::vector<VoiceSettings> voices() {
        std::lock_guard lock(mutex_);
        return voices_;
    }
    bool loaded() {
        std::lock_guard lock(mutex_);
        return loaded_;
    }

    bool failLoad = false;  // Set before any job
    std::string failOn;

private:
    std::mutex mutex_;
    std::condition_variable_any changed_;
    bool hold_ = false;
    bool loaded_ = false;
    std::vector<std::string> made_;
    std::vector<VoiceSettings> voices_;
};

class FakeModel final : public IVoiceModel {
public:
    bool installed() const override { return present; }
    // Succeeds or not as `works` says, once `hold` is lifted
    bool download(const std::function<void(int)>& progress, const std::stop_token& stop,
                  std::string& error) override {
        ++downloads;
        progress(40);
        while (hold && !stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (stop.stop_requested() || !works) {
            error = "No network.";
            return false;
        }
        progress(100);
        present = true;
        return true;
    }
    std::atomic<bool> present = true;
    std::atomic<bool> hold = false;
    std::atomic<bool> works = true;
    std::atomic<int> downloads = 0;
};

// Stands in for the UI thread's event loop
class Loop {
public:
    Poster poster() {
        return [this](std::function<void()> work) {
            std::lock_guard lock(mutex_);
            waiting_.push_back(std::move(work));
        };
    }
    void drain() {
        for (;;) {
            std::function<void()> work;
            {
                std::lock_guard lock(mutex_);
                if (waiting_.empty()) return;
                work = std::move(waiting_.front());
                waiting_.pop_front();
            }
            work();
        }
    }
    bool until(const std::function<bool()>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (std::chrono::steady_clock::now() < end) {
            drain();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }

private:
    std::mutex mutex_;
    std::deque<std::function<void()>> waiting_;
};

class TempFolder {
public:
    TempFolder() {
        std::string pattern = (std::filesystem::temp_directory_path() / "narr-XXXXXX").string();
        path_ = mkdtemp(pattern.data());
    }
    ~TempFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }
    const std::string& path() const { return path_; }

private:
    std::string path_;
};

inline Config testConfig() {
    Config config;
    config.defaultTone = "cheerful";
    config.tones = {{"cheerful", "Cheerful", "", 2}, {"bedtime", "Bedtime", "", 6}};
    return config;
}

inline StoryText story(StoryId id, ChildId child = 1) {
    const std::string n = std::to_string(id);
    return {id, child, true, {{n + "-a", {"One."}}, {n + "-b", {"Two."}}}};
}

}  // namespace littletales::narration
