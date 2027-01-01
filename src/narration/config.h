#pragma once

#include <optional>
#include <string>
#include <vector>

#include "narration/types.h"

namespace littletales::narration {

struct Tone {
    std::string id;
    std::string label;
    std::string description;
    int speakerId = 0;
};

struct Config {
    std::string defaultTone;
    std::vector<Tone> tones;
    float speed = 0.9f;
    float silenceScale = 0.2f;
    double paragraphPause = 0.4;
    int threads = 2;

    const Tone* tone(const std::string& id) const;  // Null if there is none
    VoiceSettings voiceFor(const Tone& tone) const;
};

// Empty, with the reason in `error`, if the file is missing or not right
std::optional<Config> loadConfig(const std::string& path, std::string& error);

}  // namespace littletales::narration
