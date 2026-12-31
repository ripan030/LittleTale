#pragma once

#include <string>

#include "avatar/types.h"

namespace littletales::avatar {

// One kind of avatar, made by one model
class IAvatarStyle {
public:
    virtual ~IAvatarStyle() = default;
    virtual std::string id() const = 0;  // a-z, 0-9, '-' and '_'
    virtual std::string label() const = 0;
    virtual ModelSpec model() const = 0;
    // Reads the photo as uploaded, takes the frame of it and does its own
    // pre-processing. Writes a
    // PNG to `outputPath`. Runs on a worker thread.
    virtual bool generate(const std::string& modelPath, const std::string& photoPath,
                          const Frame& frame, const std::string& outputPath,
                          std::string& error) = 0;
};

}  // namespace littletales::avatar
