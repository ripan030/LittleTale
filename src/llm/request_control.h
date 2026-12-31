#pragma once

#include <algorithm>
#include <chrono>

#include "cancel_signal.h"

namespace littletales {

// Lets one piece of work be stopped: by the user, or by running out of time.
// Make a new one for each. Safe to use from any thread.
class RequestControl {
public:
    using Clock = std::chrono::steady_clock;

    RequestControl() = default;  // No time limit
    // The time starts now
    explicit RequestControl(std::chrono::milliseconds limit)
        : deadline_(Clock::now() + limit) {}

    void cancel() { signal_.cancel(); }
    bool cancelled() const { return signal_.cancelled(); }
    bool expired() const { return Clock::now() >= deadline_; }

    // Time left, never negative. milliseconds::max() without a limit.
    std::chrono::milliseconds remaining() const {
        using std::chrono::milliseconds;
        if (deadline_ == Clock::time_point::max()) return milliseconds::max();
        // Rounded up, so that waiting this long really does use up the time
        const auto left = std::chrono::ceil<milliseconds>(deadline_ - Clock::now());
        return std::max(left, milliseconds::zero());
    }

    // Sleeps for `delay`, or less if cancelled or out of time. Returns cancelled().
    bool waitFor(std::chrono::milliseconds delay) const {
        return signal_.waitFor(std::min(delay, remaining()));
    }

private:
    const Clock::time_point deadline_ = Clock::time_point::max();
    CancelSignal signal_;
};

}  // namespace littletales
