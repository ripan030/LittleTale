#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>

namespace littletales {

// Tells work on another thread to give up. Once cancelled it stays cancelled.
class CancelSignal {
public:
    void cancel() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            cancelled_ = true;
        }
        woken_.notify_all();
    }

    bool cancelled() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return cancelled_;
    }

    // Sleeps for `delay`, or less if cancelled. Returns cancelled().
    bool waitFor(std::chrono::milliseconds delay) const {
        std::unique_lock<std::mutex> lock(mutex_);
        return woken_.wait_for(lock, delay, [this] { return cancelled_; });
    }

private:
    mutable std::mutex mutex_;
    mutable std::condition_variable woken_;
    bool cancelled_ = false;
};

}  // namespace littletales
