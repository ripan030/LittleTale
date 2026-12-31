#include "avatar/file_avatar_store.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

#include <nlohmann/json.hpp>

namespace littletales::avatar {

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

bool usableStyle(const std::string& style) {
    return !style.empty() && std::all_of(style.begin(), style.end(), [](unsigned char c) {
        return std::islower(c) || std::isdigit(c) || c == '-' || c == '_';
    });
}

// "photo" with the source's extension, if that is a plain one
std::string photoName(const std::string& sourcePath) {
    std::string extension = fs::path(sourcePath).extension().string();
    const bool plain =
        extension.size() > 1 && extension.size() <= 6 &&
        std::all_of(extension.begin() + 1, extension.end(),
                    [](unsigned char c) { return std::isalnum(c); });
    if (!plain) return "photo";
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return "photo" + extension;
}

}  // namespace

std::string FileAvatarStore::childDir(ChildId child) const {
    return root_ + "/children/" + std::to_string(child);
}

ChildRecord FileAvatarStore::load(ChildId child) const {
    const fs::path dir = childDir(child);
    ChildRecord record;
    std::error_code ignored;
    try {
        std::ifstream file(dir / "state.json");
        const json state = json::parse(file);
        record.photo = state.at("photo").get<std::string>();
        record.avatars = state.at("avatars").get<std::vector<std::string>>();
        record.chosen = state.at("chosen").get<std::string>();
        record.declined = state.at("declined").get<bool>();
        // Not there in files written before photos could be framed
        const auto frame = state.value("frame", std::vector<double>{});
        if (frame.size() == 3) record.frame = usable({frame[0], frame[1], frame[2]});
    } catch (const json::exception&) {
        // Missing or damaged: keep the photo, and let the avatars be made again
        record = {};
        for (const auto& entry : fs::directory_iterator(dir, ignored)) {
            if (entry.path().stem() == "photo") record.photo = entry.path().filename().string();
        }
    }

    // Only what is really there
    if (!record.photo.empty() &&
        (fs::path(record.photo).filename() != record.photo ||
         !fs::is_regular_file(dir / record.photo, ignored))) {
        record = {};
    }
    auto& avatars = record.avatars;
    avatars.erase(std::remove_if(avatars.begin(), avatars.end(),
                                 [&](const std::string& style) {
                                     return !usableStyle(style) ||
                                            !fs::is_regular_file(avatarPath(child, style), ignored);
                                 }),
                  avatars.end());
    // A choice outlives its file, which may be being made again
    if (!usableStyle(record.chosen)) record.chosen.clear();
    return record;
}

bool FileAvatarStore::save(ChildId child, const ChildRecord& record) const {
    const fs::path dir = childDir(child);
    const fs::path temporary = dir / "state.json.tmp";
    std::error_code error;
    fs::create_directories(dir, error);
    {
        std::ofstream file(temporary);
        file << json{{"photo", record.photo},
                     {"avatars", record.avatars},
                     {"chosen", record.chosen},
                     {"declined", record.declined},
                     {"frame", {record.frame.x, record.frame.y, record.frame.zoom}}};
        if (!file.flush()) return false;
    }
    fs::rename(temporary, dir / "state.json", error);
    return !error;
}

bool FileAvatarStore::setPhoto(ChildId child, const std::string& sourcePath, std::string& error) {
    const fs::path dir = childDir(child);
    std::error_code failed;
    if (!fs::is_regular_file(sourcePath, failed)) {
        error = "The picture could not be found.";
        return false;
    }
    // Copied first, so that a failure leaves the earlier photo as it was. The
    // source may be the stored photo itself.
    const fs::path temporary = root_ + "/incoming-" + std::to_string(child);
    fs::create_directories(root_, failed);
    fs::copy_file(sourcePath, temporary, fs::copy_options::overwrite_existing, failed);
    if (!failed) {
        fs::remove_all(dir, failed);
        fs::create_directories(dir, failed);
    }
    const std::string name = photoName(sourcePath);
    if (!failed) fs::rename(temporary, dir / name, failed);
    if (failed || !save(child, ChildRecord{name, {}, "", false, {}})) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        error = "The picture could not be saved.";
        return false;
    }
    return true;
}

bool FileAvatarStore::setFrame(ChildId child, const Frame& frame) {
    ChildRecord record = load(child);
    if (record.photo.empty()) return false;
    std::error_code ignored;
    for (const auto& style : record.avatars) fs::remove(avatarPath(child, style), ignored);
    record.avatars.clear();
    record.frame = usable(frame);
    return save(child, record);
}

std::string FileAvatarStore::photoPath(ChildId child) const {
    const ChildRecord record = load(child);
    return record.photo.empty() ? "" : childDir(child) + "/" + record.photo;
}

std::string FileAvatarStore::avatarPath(ChildId child, const std::string& style) const {
    return childDir(child) + "/" + style + ".png";
}

std::string FileAvatarStore::pendingPath(ChildId child, const std::string& style) {
    return childDir(child) + "/pending-" + std::to_string(++pending_) + "-" + style + ".png";
}

bool FileAvatarStore::keepAvatar(ChildId child, const std::string& style,
                                 const std::string& pendingPath) {
    ChildRecord record = load(child);
    std::error_code error;
    if (record.photo.empty() || !usableStyle(style)) {
        fs::remove(pendingPath, error);
        return false;
    }
    fs::rename(pendingPath, avatarPath(child, style), error);
    if (error) return false;
    if (std::find(record.avatars.begin(), record.avatars.end(), style) == record.avatars.end()) {
        record.avatars.push_back(style);
    }
    return save(child, record);
}

bool FileAvatarStore::setChoice(ChildId child, const std::string& chosen, bool declined) {
    ChildRecord record = load(child);
    if (record.photo.empty()) return false;
    record.chosen = chosen;
    record.declined = declined;
    return save(child, record);
}

void FileAvatarStore::removeChild(ChildId child) {
    std::error_code ignored;
    fs::remove_all(childDir(child), ignored);
}

void FileAvatarStore::removeAll() {
    std::error_code ignored;
    fs::remove_all(root_ + "/children", ignored);
}

void FileAvatarStore::removeOrphans(const std::vector<ChildId>& live) {
    std::error_code ignored;
    std::vector<fs::path> orphans;
    for (const auto& entry : fs::directory_iterator(root_ + "/children", ignored)) {
        const std::string name = entry.path().filename().string();
        const bool kept = std::any_of(live.begin(), live.end(), [&](ChildId child) {
            return std::to_string(child) == name;
        });
        if (!kept) orphans.push_back(entry.path());
    }
    for (const auto& orphan : orphans) fs::remove_all(orphan, ignored);
}

}  // namespace littletales::avatar
