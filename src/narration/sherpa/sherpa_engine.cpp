#include "narration/sherpa/sherpa_engine.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

#include <sherpa-onnx/c-api/c-api.h>

#include "narration/sentences.h"

namespace littletales::narration {

namespace {

namespace fs = std::filesystem;

int32_t keepGoing(const float*, int32_t, float, void* stop) {
    return static_cast<const std::stop_token*>(stop)->stop_requested() ? 0 : 1;
}

void put(std::ofstream& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out.put(static_cast<char>(value >> (8 * i)));
}

// Mono, 16 bits a sample
bool writeWav(const std::string& path, const std::vector<std::int16_t>& samples, int rate) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    const auto data = static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));
    out.write("RIFF", 4);
    put(out, 36 + data, 4);
    out.write("WAVEfmt ", 8);
    put(out, 16, 4);
    put(out, 1, 2);  // PCM
    put(out, 1, 2);  // One channel
    put(out, static_cast<std::uint32_t>(rate), 4);
    put(out, static_cast<std::uint32_t>(rate) * 2, 4);
    put(out, 2, 2);
    put(out, 16, 2);
    out.write("data", 4);
    put(out, data, 4);
    // The machine's own byte order, which is little-endian on those supported
    out.write(reinterpret_cast<const char*>(samples.data()), data);
    out.close();
    return static_cast<bool>(out);
}

}  // namespace

bool SherpaEngine::load(int threads, std::string& error) {
    if (tts_ && threads == threads_) return true;
    unload();
    const std::string model = folder_ + "/model.onnx", voices = folder_ + "/voices.bin",
                      tokens = folder_ + "/tokens.txt", data = folder_ + "/espeak-ng-data",
                      lexicon = folder_ + "/lexicon-us-en.txt";
    // sherpa-onnx ends the program on some missing files, so look first
    std::error_code ignored;
    for (const auto& file : {model, voices, tokens, lexicon}) {
        if (fs::file_size(file, ignored) == 0 || ignored) {
            error = "The voice is incomplete: " + file;
            return false;
        }
    }
    if (!fs::is_directory(data, ignored)) {
        error = "The voice is incomplete: " + data;
        return false;
    }
    SherpaOnnxOfflineTtsConfig config{};
    config.model.kokoro.model = model.c_str();
    config.model.kokoro.voices = voices.c_str();
    config.model.kokoro.tokens = tokens.c_str();
    config.model.kokoro.data_dir = data.c_str();
    config.model.kokoro.lexicon = lexicon.c_str();
    config.model.kokoro.lang = "en-us";
    config.model.num_threads = threads;
    config.max_num_sentences = 1;  // So that it can stop between sentences
    tts_ = SherpaOnnxCreateOfflineTts(&config);
    if (!tts_) {
        error = "The voice could not be started.";
        return false;
    }
    threads_ = threads;
    return true;
}

void SherpaEngine::unload() {
    if (tts_) SherpaOnnxDestroyOfflineTts(tts_);
    tts_ = nullptr;
}

bool SherpaEngine::synthesize(const ChapterText& chapter, const VoiceSettings& voice,
                              const std::string& wavPath, const std::stop_token& stop,
                              std::vector<SentenceTime>& times, std::string& error) {
    times.clear();
    if (!tts_) {
        error = "The voice is not loaded.";
        return false;
    }
    if (voice.speakerId < 0 || voice.speakerId >= SherpaOnnxOfflineTtsNumSpeakers(tts_)) {
        error = "There is no such voice.";
        return false;
    }
    SherpaOnnxGenerationConfig config{};
    config.sid = voice.speakerId;
    config.speed = voice.speed;
    config.silence_scale = voice.silenceScale;

    const int rate = SherpaOnnxOfflineTtsSampleRate(tts_);
    const auto pause = static_cast<std::size_t>(rate * voice.paragraphPause);
    std::vector<std::int16_t> samples;
    const auto speak = [&](const std::string& words) {
        const std::unique_ptr<const SherpaOnnxGeneratedAudio,
                              decltype(&SherpaOnnxDestroyOfflineTtsGeneratedAudio)>
            audio(SherpaOnnxOfflineTtsGenerateWithConfig(
                      tts_, words.c_str(), &config, keepGoing,
                      const_cast<std::stop_token*>(&stop)),
                  SherpaOnnxDestroyOfflineTtsGeneratedAudio);
        if (stop.stop_requested()) return false;
        if (!audio || audio->n <= 0) {
            error = "A line could not be spoken.";
            return false;
        }
        for (int i = 0; i < audio->n; ++i) {
            samples.push_back(
                static_cast<std::int16_t>(std::clamp(audio->samples[i], -1.0f, 1.0f) * 32767));
        }
        return true;
    };
    const auto now = [&] { return static_cast<std::int64_t>(samples.size() * 1000 / rate); };

    // The title, then each paragraph a sentence at a time, with a pause after each
    if (!chapter.title.empty()) {
        if (stop.stop_requested() || !speak(chapter.title)) return false;
        samples.insert(samples.end(), pause, 0);
    }
    for (std::size_t p = 0; p < chapter.paragraphs.size(); ++p) {
        const auto parts = sentences(chapter.paragraphs[p]);
        for (std::size_t n = 0; n < parts.size(); ++n) {
            const auto start = now();
            if (stop.stop_requested() || !speak(parts[n])) return false;
            times.push_back({static_cast<int>(p), static_cast<int>(n), start, now()});
        }
        if (!parts.empty()) samples.insert(samples.end(), pause, 0);
    }
    if (samples.empty() || !writeWav(wavPath, samples, rate)) {
        error = "The audio could not be saved.";
        return false;
    }
    return true;
}

}  // namespace littletales::narration
