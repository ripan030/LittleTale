#include "narration/config.h"

#include <fstream>
#include <set>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace littletales::narration {

const Tone* Config::tone(const std::string& id) const {
    for (const Tone& one : tones) {
        if (one.id == id) return &one;
    }
    return nullptr;
}

VoiceSettings Config::voiceFor(const Tone& one) const {
    return {one.speakerId, speed, silenceScale, paragraphPause, threads};
}

std::optional<Config> loadConfig(const std::string& path, std::string& error) {
    try {
        std::ifstream file(path);
        if (!file) throw std::runtime_error("cannot be opened");
        const auto json = nlohmann::json::parse(file);
        Config config;
        config.defaultTone = json.at("default_tone").get<std::string>();
        std::set<std::string> ids;
        for (const auto& item : json.at("tones")) {
            Tone tone{item.at("id").get<std::string>(), item.at("label").get<std::string>(),
                      item.value("description", ""), item.at("speaker_id").get<int>()};
            if (tone.id.empty() || tone.speakerId < 0 || !ids.insert(tone.id).second) {
                throw std::runtime_error("has a tone that is empty, negative or repeated");
            }
            config.tones.push_back(std::move(tone));
        }
        config.speed = json.value("speed", config.speed);
        config.silenceScale = json.value("silence_scale", config.silenceScale);
        config.paragraphPause = json.value("paragraph_pause_seconds", config.paragraphPause);
        config.threads = json.value("threads", config.threads);
        if (!config.tone(config.defaultTone)) {
            throw std::runtime_error("names a default tone it does not have");
        }
        if (config.speed < 0.5f || config.speed > 2.0f || config.silenceScale < 0.0f ||
            config.paragraphPause < 0.0 || config.paragraphPause > 5.0 || config.threads < 1) {
            throw std::runtime_error("has a setting out of range");
        }
        return config;
    } catch (const std::exception& e) {
        error = path + ": " + e.what();
        return std::nullopt;
    }
}

}  // namespace littletales::narration
