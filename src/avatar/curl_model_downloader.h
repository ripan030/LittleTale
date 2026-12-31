#pragma once

#include <functional>
#include <string>

#include "avatar/model_downloader.h"

namespace littletales::avatar {

// Downloads with libcurl, whose global setup the program must have done. A file
// is put under the model's name only once its size and SHA-256 are right.
class CurlModelDownloader final : public IModelDownloader {
public:
    // The file's SHA-256 in lower-case hexadecimal, or empty if unreadable
    using Sha256 = std::function<std::string(const std::string& path)>;

    // Only https is allowed; tests may also allow local files
    explicit CurlModelDownloader(Sha256 sha256, bool allowLocalFiles = false)
        : sha256_(std::move(sha256)), allowLocalFiles_(allowLocalFiles) {}

    bool installed(const ModelSpec& model, const std::string& folder) const override;
    bool download(const ModelSpec& model, const std::string& folder,
                  const std::atomic<bool>& cancel, std::string& error) override;

private:
    const Sha256 sha256_;
    const bool allowLocalFiles_;
};

}  // namespace littletales::avatar
