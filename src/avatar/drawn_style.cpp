#include "avatar/drawn_style.h"

#include "avatar/model_run.h"

namespace littletales::avatar {

ModelSpec DrawnStyle::model() const {
    return {"dctnet_handdrawn_h.onnx",
            "https://huggingface.co/alishba96/dctnet_handdrawn_h/resolve/"
            "939c2435e0f398a0e3b2538dd6a4cb1a96fdf5ef/dctnet_handdrawn_h.onnx",
            "8884b16278bfc9b69ca2cb14bfc0bf81e92e21b42ee09670d2fa63604c3dfe25",
            5887660};
}

bool DrawnStyle::generate(const std::string& modelPath, const std::string& photoPath,
                          const Frame& frame, const std::string& outputPath,
                          std::string& error) {
    return generateDct(modelPath, photoPath, frame, outputPath, error);
}

}  // namespace littletales::avatar
