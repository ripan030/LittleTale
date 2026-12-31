#include "avatar/jp_face_style.h"

#include "avatar/model_run.h"

namespace littletales::avatar {

ModelSpec JpFaceStyle::model() const {
    return {"AnimeGANv3_JP_face.onnx",
            "https://huggingface.co/vumichien/AnimeGANv3_JP_face/resolve/"
            "558481a522604ef620fedb6712bba6c410705dbc/AnimeGANv3_JP_face.onnx",
            "1e5f85aa230c64df96278b26bf51bc75d4327156e2f8606e613fa1574d8a6fff",
            6098380};
}

bool JpFaceStyle::generate(const std::string& modelPath, const std::string& photoPath,
                           const Frame& frame, const std::string& outputPath,
                           std::string& error) {
    return generateFace(modelPath, photoPath, frame, outputPath, error);
}

}  // namespace littletales::avatar
