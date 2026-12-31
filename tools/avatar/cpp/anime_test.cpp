// Turns a portrait into an anime picture with a local ONNX model.
// Usage: anime_test MODEL.onnx PHOTO.jpg OUTPUT.png

#include <algorithm>
#include <chrono>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

#include <opencv2/dnn.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

namespace {

constexpr int kSize = 512;

// Photo -> blob of shape (1, 3, kSize, kSize), RGB, with values from -1 to 1
cv::Mat prepare(const std::string& path) {
    // IMREAD_COLOR also turns the photo the right way up
    const cv::Mat photo = cv::imread(path, cv::IMREAD_COLOR);
    if (photo.empty()) throw std::runtime_error("cannot read " + path);

    const int side = std::min(photo.cols, photo.rows);
    const cv::Rect middle((photo.cols - side) / 2, (photo.rows - side) / 2, side, side);
    cv::Mat square;
    cv::resize(photo(middle), square, cv::Size(kSize, kSize), 0, 0,
               side > kSize ? cv::INTER_AREA : cv::INTER_LANCZOS4);

    const bool swapRedAndBlue = true;  // OpenCV reads BGR, the model wants RGB
    return cv::dnn::blobFromImage(square, 1.0 / 127.5, cv::Size(),
                                  cv::Scalar::all(127.5), swapRedAndBlue);
}

// The model's (1, 3, height, width) output -> picture
cv::Mat toImage(const cv::Mat& output) {
    if (output.dims != 4 || output.size[0] != 1 || output.size[1] != 3) {
        throw std::runtime_error("unexpected model output shape");
    }
    const int height = output.size[2];
    const int width = output.size[3];

    std::vector<cv::Mat> planes;  // Blue, green, red
    for (int channel = 2; channel >= 0; --channel) {
        planes.emplace_back(height, width, CV_32F,
                            const_cast<float*>(output.ptr<float>(0, channel)));
    }
    cv::Mat merged, image;
    cv::merge(planes, merged);
    merged.convertTo(image, CV_8UC3, 127.5, 127.5);  // Also clips to 0..255
    return image;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc != 4) {
        std::cerr << "Usage: " << argv[0] << " MODEL.onnx PHOTO.jpg OUTPUT.png\n";
        return 2;
    }
    try {
        cv::dnn::Net net = cv::dnn::readNetFromONNX(argv[1]);
        net.setInput(prepare(argv[2]));

        const auto start = std::chrono::steady_clock::now();
        const cv::Mat output = net.forward();
        const std::chrono::duration<double> taken = std::chrono::steady_clock::now() - start;
        std::cout << "converted in " << taken.count() << " s\n";

        if (!cv::imwrite(argv[3], toImage(output))) {
            throw std::runtime_error(std::string("cannot write ") + argv[3]);
        }
        std::cout << "saved " << argv[3] << "\n";
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
