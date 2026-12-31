#pragma once

#include <functional>

namespace littletales {

class ITaskRunner {
public:
    using Done = std::function<void()>;

    virtual ~ITaskRunner() = default;

    // Runs `work`, then runs what it returns on the UI thread.
    virtual void run(std::function<Done()> work) = 0;
};

// Runs everything at once on the calling thread.
class InlineRunner final : public ITaskRunner {
public:
    void run(std::function<Done()> work) override { work()(); }
};

}  // namespace littletales
