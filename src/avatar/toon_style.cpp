#include "avatar/toon_style.h"

#include "avatar/model_run.h"

namespace littletales::avatar {

ModelSpec ToonStyle::model() const {
    return {"dctnet_3d.onnx",
            "https://huggingface.co/alishba96/dctnet_3d/resolve/"
            "a087f57714df0c17814193dafcc8ecb70aeaed4a/dctnet_3d.onnx",
            "21ed9f6a764812556932e6972cf7ee621dafd2970b3ad6cead9a8bae7a1a75b9",
            5887534};
}

bool ToonStyle::generate(const std::string& modelPath, const std::string& photoPath,
                         const Frame& frame, const std::string& outputPath, std::string& error) {
    return generateDct(modelPath, photoPath, frame, outputPath, error);
}

}  // namespace littletales::avatar
