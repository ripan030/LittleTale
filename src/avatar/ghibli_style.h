#pragma once

#include <string>

#include "avatar/avatar_style.h"

namespace littletales::avatar {

// AnimeGANv3's Ghibli face model, run with ONNX Runtime. Like the anime style it
// takes the framed square of the photo and makes a 512 x 512 picture.
class GhibliStyle final : public IAvatarStyle {
public:
    std::string id() const override { return "ghibli"; }
    std::string label() const override { return "Ghibli"; }
    ModelSpec model() const override;
    bool generate(const std::string& modelPath, const std::string& photoPath,
                  const Frame& frame, const std::string& outputPath,
                  std::string& error) override;
};

}  // namespace littletales::avatar
