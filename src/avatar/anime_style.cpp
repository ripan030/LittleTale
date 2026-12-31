#include "avatar/anime_style.h"

#include <exception>
#include <stdexcept>
#include <vector>

#include <opencv2/imgcodecs.hpp>

#include "avatar/model_run.h"

namespace littletales::avatar {

namespace {

constexpr int kSize = 512;

// Photo -> (1, 3, kSize, kSize), RGB, with values from -1 to 1
Tensor prepare(const std::string& path, const Frame& frame) {
    const cv::Mat square = framedSquare(path, frame, kSize);
    std::vector<cv::Mat> planes;
    cv::split(square, planes);  // Blue, green, red
    Tensor input{{}, {1, 3, kSize, kSize}};
    for (int channel = 2; channel >= 0; --channel) {
        cv::Mat plane;
        planes[channel].convertTo(plane, CV_32F, 1.0 / 127.5, -1);
        input.values.insert(input.values.end(), plane.begin<float>(), plane.end<float>());
    }
    return input;
}

// The model's (1, 3, height, width) output -> picture
cv::Mat toImage(Tensor& output) {
    if (output.shape.size() != 4 || output.shape[0] != 1 || output.shape[1] != 3) {
        throw std::runtime_error("The model gave something unexpected.");
    }
    const int height = static_cast<int>(output.shape[2]);
    const int width = static_cast<int>(output.shape[3]);
    std::vector<cv::Mat> planes;  // Blue, green, red
    for (int channel = 2; channel >= 0; --channel) {
        planes.emplace_back(height, width, CV_32F,
                            output.values.data() + channel * height * width);
    }
    cv::Mat merged, image;
    cv::merge(planes, merged);
    merged.convertTo(image, CV_8UC3, 127.5, 127.5);  // Also clips to 0..255
    return image;
}

}  // namespace

ModelSpec AnimeStyle::model() const {
    return {"face_paint_512_v2_0.onnx",
            "https://huggingface.co/akhaliq/AnimeGANv2-ONNX/resolve/"
            "980ee341c8a3b45ae59bb10072a4f0383d96811a/face_paint_512_v2_0.onnx",
            "1381b17ed988e14a1f3cf8954d88073c0884ff4b70128ebe599f0d6021bca63e",
            8594990};
}

bool AnimeStyle::generate(const std::string& modelPath, const std::string& photoPath,
                          const Frame& frame, const std::string& outputPath,
                          std::string& error) {
    try {
        Tensor input = prepare(photoPath, frame);  // First: it costs the least
        Tensor output = runModel(modelPath, std::move(input));
        if (!cv::imwrite(outputPath, toImage(output))) {
            error = "The avatar could not be saved.";
            return false;
        }
        return true;
    } catch (const std::exception& failure) {
        error = failure.what();
        return false;
    }
}

}  // namespace littletales::avatar
