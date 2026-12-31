#include "avatar/model_run.h"

#include <exception>
#include <stdexcept>
#include <utility>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <onnxruntime_cxx_api.h>

namespace littletales::avatar {

namespace {

constexpr int kSize = 512;

// Photo -> (1, kSize, kSize, 3), RGB, with values from -1 to 1
Tensor prepare(const std::string& path, const Frame& frame) {
    cv::Mat rgb, scaled;
    cv::cvtColor(framedSquare(path, frame, kSize), rgb, cv::COLOR_BGR2RGB);
    rgb.convertTo(scaled, CV_32F, 1.0 / 127.5, -1);
    const float* data = scaled.ptr<float>();  // In one piece: it was just made
    return {{data, data + scaled.total() * 3}, {1, kSize, kSize, 3}};
}

// The model's (1, height, width, 3) output -> picture
cv::Mat toImage(Tensor& output) {
    if (output.shape.size() != 4 || output.shape[0] != 1 || output.shape[3] != 3) {
        throw std::runtime_error("The model gave something unexpected.");
    }
    const cv::Mat rgb(static_cast<int>(output.shape[1]), static_cast<int>(output.shape[2]),
                      CV_32FC3, output.values.data());
    cv::Mat bytes, image;
    rgb.convertTo(bytes, CV_8UC3, 127.5, 127.5);  // Also clips to 0..255
    cv::cvtColor(bytes, image, cv::COLOR_RGB2BGR);
    return image;
}

// Photo -> (kSize, kSize, 3), BGR as OpenCV has it, with values from 0 to 255
Tensor prepareDct(const std::string& path, const Frame& frame) {
    cv::Mat values;
    framedSquare(path, frame, kSize).convertTo(values, CV_32F);
    const float* data = values.ptr<float>();  // In one piece: it was just made
    return {{data, data + values.total() * 3}, {kSize, kSize, 3}};
}

// The model's (height, width, 3) output -> picture
cv::Mat dctImage(Tensor& output) {
    if (output.shape.size() != 3 || output.shape[2] != 3) {
        throw std::runtime_error("The model gave something unexpected.");
    }
    const cv::Mat bgr(static_cast<int>(output.shape[0]), static_cast<int>(output.shape[1]),
                      CV_32FC3, output.values.data());
    cv::Mat image;
    bgr.convertTo(image, CV_8UC3);
    return image;
}

}  // namespace

cv::Mat framedSquare(const std::string& photoPath, const Frame& frame, int size) {
    // IMREAD_COLOR also turns the photo the right way up
    const cv::Mat photo = cv::imread(photoPath, cv::IMREAD_COLOR);
    if (photo.empty()) throw std::runtime_error("This picture can't be read.");

    const Square framed = squareOf(frame, photo.cols, photo.rows);
    const cv::Rect part(framed.left, framed.top, framed.side, framed.side);
    cv::Mat square;
    cv::resize(photo(part), square, cv::Size(size, size), 0, 0,
               framed.side > size ? cv::INTER_AREA : cv::INTER_LANCZOS4);
    return square;
}

Tensor runModel(const std::string& modelPath, Tensor input) {
    // One for the program, as ONNX Runtime asks
    static const Ort::Env environment(ORT_LOGGING_LEVEL_ERROR, "littletales");
    Ort::Session session(environment, modelPath.c_str(), Ort::SessionOptions{});

    Ort::AllocatorWithDefaultOptions allocator;
    const auto inputName = session.GetInputNameAllocated(0, allocator);
    const auto outputName = session.GetOutputNameAllocated(0, allocator);
    const char* inputs[] = {inputName.get()};
    const char* outputs[] = {outputName.get()};

    const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    const Ort::Value value = Ort::Value::CreateTensor<float>(
        memory, input.values.data(), input.values.size(), input.shape.data(), input.shape.size());
    const auto results = session.Run(Ort::RunOptions{nullptr}, inputs, &value, 1, outputs, 1);

    const auto info = results.front().GetTensorTypeAndShapeInfo();
    if (info.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8) {
        const std::uint8_t* bytes = results.front().GetTensorData<std::uint8_t>();
        return {{bytes, bytes + info.GetElementCount()}, info.GetShape()};
    }
    if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
        throw std::runtime_error("The model gave something unexpected.");
    }
    const float* data = results.front().GetTensorData<float>();
    return {{data, data + info.GetElementCount()}, info.GetShape()};
}

bool generateFace(const std::string& modelPath, const std::string& photoPath,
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

bool generateDct(const std::string& modelPath, const std::string& photoPath,
                 const Frame& frame, const std::string& outputPath,
                 std::string& error) {
    try {
        Tensor input = prepareDct(photoPath, frame);  // First: it costs the least
        Tensor output = runModel(modelPath, std::move(input));
        if (!cv::imwrite(outputPath, dctImage(output))) {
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
