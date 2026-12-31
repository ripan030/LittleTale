#include "avatar/avatar_service.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <utility>

namespace littletales::avatar {

namespace {

constexpr const char* kUnusable = "This picture can't be used.";

}  // namespace

AvatarService::AvatarService(IAvatarStore& store,
                             std::vector<std::unique_ptr<IAvatarStyle>> styles,
                             IModelDownloader& downloader, ITaskRunner& downloads,
                             ITaskRunner& generation, std::string modelFolder)
    : store_(store),
      styles_(std::move(styles)),
      downloader_(downloader),
      downloads_(downloads),
      generation_(generation),
      modelFolder_(std::move(modelFolder)) {
    for (const auto& style : styles_) {
        models_.push_back(downloader_.installed(style->model(), modelFolder_) ? ModelState::Ready
                                                                              : ModelState::Missing);
    }
}

void AvatarService::downloadModels() {
    for (std::size_t i = 0; i < styles_.size(); ++i) {
        if (models_[i] == ModelState::Ready || models_[i] == ModelState::Downloading) continue;
        models_[i] = ModelState::Downloading;
        changed();
        downloads_.run([this, i, model = styles_[i]->model(), cancel = cancel_,
                        folder = modelFolder_]() -> ITaskRunner::Done {
            std::string error;
            bool ok = false;
            try {
                ok = downloader_.download(model, folder, *cancel, error);
            } catch (const std::exception&) {
                ok = false;
            }
            return [this, i, ok] {
                models_[i] = ok ? ModelState::Ready : ModelState::Failed;
                if (ok) {
                    // Photos that were waiting for this model
                    for (const auto& entry : versions_) {
                        const ChildRecord record = store_.load(entry.first);
                        if (!record.declined) generateMissing(entry.first);
                    }
                }
                changed();
            };
        });
    }
}

void AvatarService::forgetRunning(ChildId child) {
    ++versions_[child];
    failed_.erase(child);
    for (std::size_t i = 0; i < styles_.size(); ++i) running_.erase({child, i});
}

bool AvatarService::setPhoto(ChildId child, const std::string& sourcePath, std::string& error,
                             const Frame& frame) {
    if (!store_.setPhoto(child, sourcePath, error)) return false;
    forgetRunning(child);
    if (!(frame == Frame{})) store_.setFrame(child, frame);
    generateMissing(child);
    changed();
    return true;
}

void AvatarService::setFrame(ChildId child, const Frame& frame) {
    const ChildRecord record = store_.load(child);
    if (record.photo.empty() || record.frame == usable(frame)) return;
    if (!store_.setFrame(child, frame)) return;
    forgetRunning(child);
    if (!record.declined) generateMissing(child);
    changed();
}

void AvatarService::removePhoto(ChildId child) {
    forgetRunning(child);
    store_.removeChild(child);
    changed();
}

void AvatarService::tryAvatar(ChildId child) {
    const ChildRecord record = store_.load(child);
    if (record.photo.empty()) return;
    store_.setChoice(child, record.chosen, false);
    versions_.emplace(child, 0);
    failed_.erase(child);
    generateMissing(child);
    changed();
}

bool AvatarService::choose(ChildId child, const std::string& style) {
    const ChildRecord record = store_.load(child);
    if (std::find(record.avatars.begin(), record.avatars.end(), style) == record.avatars.end()) {
        return false;
    }
    const bool saved = store_.setChoice(child, style, false);
    changed();
    return saved;
}

void AvatarService::decline(ChildId child) {
    store_.setChoice(child, "", true);
    changed();
}

void AvatarService::removeAll() {
    for (auto& entry : versions_) ++entry.second;
    running_.clear();
    failed_.clear();
    store_.removeAll();
    changed();
}

void AvatarService::reconcile(const std::vector<ChildId>& live) {
    store_.removeOrphans(live);
    for (const ChildId child : live) {
        const ChildRecord record = store_.load(child);
        if (record.photo.empty()) continue;
        versions_.emplace(child, 0);
        if (!record.declined) generateMissing(child);
    }
    changed();
}

void AvatarService::generateMissing(ChildId child) {
    const ChildRecord record = store_.load(child);
    if (record.photo.empty()) return;
    for (std::size_t i = 0; i < styles_.size(); ++i) {
        const auto& made = record.avatars;
        if (models_[i] != ModelState::Ready || running_.count({child, i}) ||
            std::find(made.begin(), made.end(), styles_[i]->id()) != made.end()) {
            continue;
        }
        generate(child, i);
    }
}

void AvatarService::generate(ChildId child, std::size_t style) {
    IAvatarStyle* maker = styles_[style].get();
    const std::string model = modelFolder_ + "/" + maker->model().file;
    const std::string photo = store_.photoPath(child);
    const std::string pending = store_.pendingPath(child, maker->id());
    const std::uint64_t version = versions_[child];
    running_.insert({child, style});

    generation_.run([this, child, style, maker, model, photo, pending, version,
                     frame = store_.load(child).frame]() -> ITaskRunner::Done {
        std::string error;
        bool ok = false;
        try {
            ok = maker->generate(model, photo, frame, pending, error);
        } catch (const std::exception&) {
            ok = false;
        }
        return [this, child, style, maker, pending, version, ok] {
            std::error_code ignored;
            if (versions_[child] != version) {
                std::filesystem::remove(pending, ignored);  // Made from an old photo
                return;
            }
            running_.erase({child, style});
            if (!ok || !store_.keepAvatar(child, maker->id(), pending)) {
                std::filesystem::remove(pending, ignored);
                failed_[child].insert(style);
            }
            changed();
        };
    });
}

bool AvatarService::generating(ChildId child) const {
    const auto found = running_.lower_bound({child, 0});
    return found != running_.end() && found->first == child;
}

AvatarStatus AvatarService::status(ChildId child) const {
    AvatarStatus status;
    const ChildRecord record = store_.load(child);
    if (record.photo.empty()) return status;

    for (const auto& style : styles_) {
        if (std::find(record.avatars.begin(), record.avatars.end(), style->id()) !=
            record.avatars.end()) {
            status.suggestions.push_back({style->id(), style->label()});
        }
    }
    // Chosen only once its avatar is there
    if (std::find(record.avatars.begin(), record.avatars.end(), record.chosen) !=
        record.avatars.end()) {
        status.chosen = record.chosen;
    }
    status.frame = record.frame;
    const auto failed = failed_.find(child);
    if (!styles_.empty() && failed != failed_.end() && failed->second.size() == styles_.size()) {
        status.error = kUnusable;
    }

    if (!status.chosen.empty()) status.state = AvatarState::Chosen;
    else if (record.declined) status.state = AvatarState::Declined;
    else if (generating(child)) status.state = AvatarState::Generating;
    else if (!status.suggestions.empty()) status.state = AvatarState::Suggested;
    else status.state = AvatarState::PhotoSaved;
    return status;
}

ModelState AvatarService::modelState() const {
    const auto any = [this](ModelState state) {
        return std::find(models_.begin(), models_.end(), state) != models_.end();
    };
    if (any(ModelState::Downloading)) return ModelState::Downloading;
    if (any(ModelState::Failed)) return ModelState::Failed;
    if (any(ModelState::Missing)) return ModelState::Missing;
    return ModelState::Ready;
}

std::string AvatarService::chosenPath(ChildId child) const {
    const ChildRecord record = store_.load(child);
    const auto& made = record.avatars;
    return std::find(made.begin(), made.end(), record.chosen) == made.end()
               ? ""
               : store_.avatarPath(child, record.chosen);
}

}  // namespace littletales::avatar
