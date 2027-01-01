#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "narration/speech_engine.h"

namespace littletales::narration {

// Which voice to fetch
struct VoiceSpec {
    std::string url;
    std::uint64_t bytes = 0;  // Of the archive
    std::string sha256;       // Of the archive
    std::string folder;       // The one folder inside it
    std::uint64_t spaceNeeded = 0;  // While it is being unpacked
};

// Kokoro, as sherpa-onnx publishes it
VoiceSpec kokoroVoice();

// A file's SHA-256 in lower-case hexadecimal, or empty if it cannot be read
using Sha256 = std::function<std::string(const std::string& path)>;

// The voice in a folder of its own: fetched with libcurl, unpacked with tar
class DownloadedVoice final : public IVoiceModel {
public:
    DownloadedVoice(std::string folder, VoiceSpec spec, Sha256 sha256,
                    bool allowLocalFiles = false)
        : folder_(std::move(folder)),
          spec_(std::move(spec)),
          sha256_(std::move(sha256)),
          allowLocalFiles_(allowLocalFiles) {}

    std::string path() const { return folder_ + "/" + spec_.folder; }
    bool installed() const override;
    bool download(const std::function<void(int)>& progress, const std::stop_token& stop,
                  std::string& error) override;

private:
    bool fetch(const std::string& to, const std::function<void(int)>& progress,
               const std::stop_token& stop, std::string& error) const;

    const std::string folder_;
    const VoiceSpec spec_;
    const Sha256 sha256_;
    const bool allowLocalFiles_;
};

}  // namespace littletales::narration
