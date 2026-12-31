#pragma once

#include <string>

#include "avatar/avatar_style.h"

namespace littletales::avatar {

// AnimeGANv3's JP face model: a flat Japanese anime face that keeps much less of
// the person than the other styles
class JpFaceStyle final : public IAvatarStyle {
public:
    std::string id() const override { return "jpface"; }
    std::string label() const override { return "Manga"; }
    ModelSpec model() const override;
    bool generate(const std::string& modelPath, const std::string& photoPath,
                  const Frame& frame, const std::string& outputPath,
                  std::string& error) override;
};

}  // namespace littletales::avatar
