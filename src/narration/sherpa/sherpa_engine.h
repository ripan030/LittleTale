#pragma once

#include <string>

#include "narration/speech_engine.h"

struct SherpaOnnxOfflineTts;

namespace littletales::narration {

// Speech from Kokoro, run by sherpa-onnx
class SherpaEngine final : public ISpeechEngine {
public:
    // The folder of the unpacked voice model
    explicit SherpaEngine(std::string modelFolder) : folder_(std::move(modelFolder)) {}
    ~SherpaEngine() override { unload(); }
    SherpaEngine(const SherpaEngine&) = delete;
    SherpaEngine& operator=(const SherpaEngine&) = delete;

    bool load(int threads, std::string& error) override;
    void unload() override;
    bool synthesize(const ChapterText& chapter, const VoiceSettings& voice,
                    const std::string& wavPath, const std::stop_token& stop,
                    std::vector<SentenceTime>& times, std::string& error) override;

private:
    const std::string folder_;
    const SherpaOnnxOfflineTts* tts_ = nullptr;
    int threads_ = 0;
};

}  // namespace littletales::narration
