#include "avatar/ghibli_style.h"

#include "avatar/model_run.h"

namespace littletales::avatar {

ModelSpec GhibliStyle::model() const {
    return {"AnimeGANv3_large_Ghibli_c1_e299.onnx",
            "https://github.com/TachibanaYoshino/AnimeGANv3_Portrait_Inference/releases/"
            "download/1.0/AnimeGANv3_large_Ghibli_c1_e299.onnx",
            "ad950eabe2a556424b1cacf0f4b7847777ea44033482e673771da878054c1e37",
            6971598};
}

bool GhibliStyle::generate(const std::string& modelPath, const std::string& photoPath,
                           const Frame& frame, const std::string& outputPath,
                           std::string& error) {
    return generateFace(modelPath, photoPath, frame, outputPath, error);
}

}  // namespace littletales::avatar
