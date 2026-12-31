#pragma once

#include <string>

#include "avatar/avatar_style.h"

namespace littletales::avatar {

// DCT-Net's 3D head model: a smooth 3D-cartoon face
class ToonStyle final : public IAvatarStyle {
public:
    std::string id() const override { return "toon3d"; }
    std::string label() const override { return "Toybox"; }
    ModelSpec model() const override;
    bool generate(const std::string& modelPath, const std::string& photoPath,
                  const Frame& frame, const std::string& outputPath,
                  std::string& error) override;
};

}  // namespace littletales::avatar
