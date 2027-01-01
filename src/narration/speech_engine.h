#pragma once

#include <functional>
#include <stop_token>
#include <string>

#include "narration/types.h"

namespace littletales::narration {

// Turns text into sound. Used from the worker's thread only.
class ISpeechEngine {
public:
    virtual ~ISpeechEngine() = default;
    // Nothing to do if already loaded
    virtual bool load(int threads, std::string& error) = 0;
    virtual void unload() = 0;
    // Writes one chapter, its title first, into a folder that exists, and says
    // when each sentence is heard. False, with the reason, if it could not or
    // was told to stop.
    virtual bool synthesize(const ChapterText& chapter, const VoiceSettings& voice,
                            const std::string& wavPath, const std::stop_token& stop,
                            std::vector<SentenceTime>& times, std::string& error) = 0;
};

// The downloaded voice
class IVoiceModel {
public:
    virtual ~IVoiceModel() = default;
    virtual bool installed() const = 0;  // Cheap enough for the UI thread
    // Runs on a thread of its own. Nothing counts as installed unless it
    // returns true. `progress` is told a percentage.
    virtual bool download(const std::function<void(int)>& progress, const std::stop_token& stop,
                          std::string& error) = 0;
};

}  // namespace littletales::narration
