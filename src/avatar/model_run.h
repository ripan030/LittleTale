#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <opencv2/core.hpp>

#include "avatar/types.h"

// What the avatar styles share
namespace littletales::avatar {

// The framed square of the photo, turned upright, at size x size in OpenCV's
// BGR. Throws if the photo cannot be read.
cv::Mat framedSquare(const std::string& photoPath, const Frame& frame, int size);

struct Tensor {
    std::vector<float> values;
    std::vector<std::int64_t> shape;
};

// Runs an ONNX model of one input and one output with ONNX Runtime. The input is
// floats; the output may be floats or bytes, and comes back as floats. Throws if
// the model cannot be loaded or run.
Tensor runModel(const std::string& modelPath, Tensor input);

// The whole of generate() for an AnimeGANv3 face model: the framed square at
// 512 x 512 in, a 512 x 512 picture out, both laid out height x width x RGB
bool generateFace(const std::string& modelPath, const std::string& photoPath, const Frame& frame,
                  const std::string& outputPath, std::string& error);

// The same for a DCT-Net head model: height x width x BGR, 0 to 255, with bytes out
bool generateDct(const std::string& modelPath, const std::string& photoPath, const Frame& frame,
                 const std::string& outputPath, std::string& error);

}  // namespace littletales::avatar
