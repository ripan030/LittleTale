#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// The avatar feature. It uses no Qt and nothing of the stories.
namespace littletales::avatar {

using ChildId = std::int64_t;

// Where a child stands with avatars
enum class AvatarState { NoPhoto, PhotoSaved, Generating, Suggested, Chosen, Declined };

enum class ModelState { Missing, Downloading, Ready, Failed };

// A model file to be downloaded
struct ModelSpec {
    std::string file;    // Its name on disk
    std::string url;
    std::string sha256;  // Lower-case hexadecimal
    std::uint64_t bytes = 0;
};

// The square of the photo that shows the child. It drives the circle on screen
// and what an avatar is made from. The photo's file is never cut.
struct Frame {
    double x = 0.5;    // Its centre, as a part of the upright photo's width
    double y = 0.5;    // and of its height
    double zoom = 1;   // 1 takes the whole shorter side

    bool operator==(const Frame& other) const {
        return x == other.x && y == other.y && zoom == other.zoom;
    }
};

inline constexpr double kMaxZoom = 2.5;

// Within bounds, and the default for what is not a number
inline Frame usable(Frame frame) {
    const auto within = [](double value, double low, double high, double otherwise) {
        return std::isfinite(value) ? std::clamp(value, low, high) : otherwise;
    };
    return {within(frame.x, 0, 1, 0.5), within(frame.y, 0, 1, 0.5),
            within(frame.zoom, 1, kMaxZoom, 1)};
}

struct Square {
    int left = 0, top = 0, side = 0;
};

// The frame in the pixels of a photo, kept inside it
inline Square squareOf(const Frame& asked, int width, int height) {
    const Frame frame = usable(asked);
    const int side = std::max(1, static_cast<int>(std::min(width, height) / frame.zoom));
    const auto start = [side](double centre, int length) {
        return std::clamp(static_cast<int>(centre * length - side / 2.0), 0, length - side);
    };
    return {start(frame.x, width), start(frame.y, height), side};
}

// What is kept of one child
struct ChildRecord {
    std::string photo;                 // File name; empty without a photo
    std::vector<std::string> avatars;  // IDs of the styles already made
    std::string chosen;                // A style ID, or empty
    bool declined = false;             // Do not suggest again unless asked
    Frame frame;
};

}  // namespace littletales::avatar
