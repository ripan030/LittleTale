#pragma once

#include <string>

#include "avatar/avatar_style.h"

namespace littletales::avatar {

// AnimeGANv2's face model, run with ONNX Runtime. It takes the framed square of the
// photo, turned upright, and makes a 512 x 512 picture.
class AnimeStyle final : public IAvatarStyle {
public:
    std::string id() const override { return "anime"; }
    std::string label() const override { return "Canvas"; }
    ModelSpec model() const override;
    bool generate(const std::string& modelPath, const std::string& photoPath,
                  const Frame& frame, const std::string& outputPath,
                  std::string& error) override;
};

}  // namespace littletales::avatar
