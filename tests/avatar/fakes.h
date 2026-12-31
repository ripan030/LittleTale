#pragma once

#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "avatar/avatar_service.h"
#include "avatar/file_avatar_store.h"
#include "temp_dir.h"

namespace littletales::avatar {

// Holds work until told to run it
class ManualRunner final : public ITaskRunner {
public:
    void run(std::function<Done()> work) override { queue_.push_back(std::move(work)); }
    std::size_t waiting() const { return queue_.size(); }
    void runAll() {
        while (!queue_.empty()) {
            auto work = std::move(queue_.front());
            queue_.pop_front();
            work()();
        }
    }

private:
    std::deque<std::function<Done()>> queue_;
};

// A real picture, so that whatever shows an avatar can read it
inline constexpr unsigned char kOnePixelPng[] = {137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82, 0, 0, 0, 1, 0, 0, 0, 1, 8, 2, 0, 0, 0, 144, 119, 83, 222, 0, 0, 0, 12, 73, 68, 65, 84, 120, 156, 99, 168, 47, 191, 11, 0, 3, 76, 1, 212, 177, 103, 174, 167, 0, 0, 0, 0, 73, 69, 78, 68, 174, 66, 96, 130};

class FakeStyle final : public IAvatarStyle {
public:
    explicit FakeStyle(std::string id, bool works = true) : id_(std::move(id)), works_(works) {}
    std::string id() const override { return id_; }
    std::string label() const override { return "The " + id_; }
    ModelSpec model() const override { return {id_ + ".onnx", "unused", "unused", 1}; }
    Frame lastFrame;  // Of the latest avatar asked for
    bool generate(const std::string&, const std::string&, const Frame& frame,
                  const std::string& outputPath, std::string& error) override {
        lastFrame = frame;
        if (!works_) {
            error = "no";
            return false;
        }
        std::ofstream file(outputPath, std::ios::binary);
        file.write(reinterpret_cast<const char*>(kOnePixelPng), sizeof kOnePixelPng);
        return true;
    }

private:
    const std::string id_;
    const bool works_;
};

class FakeDownloader final : public IModelDownloader {
public:
    bool installed(const ModelSpec& model, const std::string&) const override {
        return present.count(model.file) > 0;
    }
    bool download(const ModelSpec& model, const std::string&, const std::atomic<bool>& cancel,
                  std::string& error) override {
        ++downloads;
        if (fails || cancel) {
            error = "no network";
            return false;
        }
        present.insert(model.file);
        return true;
    }

    std::set<std::string> present;
    bool fails = false;
    int downloads = 0;
};

}  // namespace littletales::avatar
