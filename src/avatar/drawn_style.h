#pragma once

#include <string>

#include "avatar/avatar_style.h"

namespace littletales::avatar {

// DCT-Net's hand-drawn head model: thin drawn outlines, close to the photo
class DrawnStyle final : public IAvatarStyle {
public:
    std::string id() const override { return "drawn"; }
    std::string label() const override { return "Doodle"; }
    ModelSpec model() const override;
    bool generate(const std::string& modelPath, const std::string& photoPath,
                  const Frame& frame, const std::string& outputPath,
                  std::string& error) override;
};

}  // namespace littletales::avatar
