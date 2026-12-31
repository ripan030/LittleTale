#pragma once

#include <atomic>
#include <string>

#include "avatar/types.h"

namespace littletales::avatar {

// Puts model files in a folder
class IModelDownloader {
public:
    virtual ~IModelDownloader() = default;
    // Cheap enough for the UI thread
    virtual bool installed(const ModelSpec& model, const std::string& folder) const = 0;
    // Runs on a worker thread. Leaves no model behind unless it returns true.
    virtual bool download(const ModelSpec& model, const std::string& folder,
                          const std::atomic<bool>& cancel, std::string& error) = 0;
};

}  // namespace littletales::avatar
