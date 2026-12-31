#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar/avatar_store.h"
#include "avatar/avatar_style.h"
#include "avatar/model_downloader.h"
#include "ui/task_runner.h"

namespace littletales::avatar {

struct StyleInfo {
    std::string id;
    std::string label;
};

struct AvatarStatus {
    AvatarState state = AvatarState::NoPhoto;
    std::vector<StyleInfo> suggestions;  // The avatars made so far
    std::string chosen;                  // A style ID, or empty
    std::string error;                   // To show the parent; empty if all is well
    Frame frame;
};

// All the rules of the feature. Call it from one thread, the one the runners
// hand results back to. Finish the runners before destroying it.
class AvatarService {
public:
    using Listener = std::function<void()>;

    // The store, downloader and runners must outlive this
    AvatarService(IAvatarStore& store, std::vector<std::unique_ptr<IAvatarStyle>> styles,
                  IModelDownloader& downloader, ITaskRunner& downloads, ITaskRunner& generation,
                  std::string modelFolder);

    // Called after anything changes
    void setListener(Listener listener) { listener_ = std::move(listener); }

    // Fetches the models that are not there. Also the way to try again.
    void downloadModels();
    // Stops a download that is running
    void shutdown() { *cancel_ = true; }

    bool setPhoto(ChildId child, const std::string& sourcePath, std::string& error,
                  const Frame& frame = {});
    // Frames the photo anew, and makes the avatars again
    void setFrame(ChildId child, const Frame& frame);
    void removePhoto(ChildId child);  // With every avatar made from it
    // Makes whatever is missing, and forgets an earlier "Not now"
    void tryAvatar(ChildId child);
    bool choose(ChildId child, const std::string& style);
    // "Not now" and "Use no avatar": keeps the files, shows nothing
    void decline(ChildId child);
    void removeAll();
    // At start: drops what belongs to no profile, and goes on with the rest
    void reconcile(const std::vector<ChildId>& live);

    AvatarStatus status(ChildId child) const;
    ModelState modelState() const;  // Of all the models together
    std::string photoPath(ChildId child) const { return store_.photoPath(child); }
    std::string avatarPath(ChildId child, const std::string& style) const {
        return store_.avatarPath(child, style);
    }
    // The chosen avatar's file, or empty
    std::string chosenPath(ChildId child) const;

private:
    // Makes results still on their way count for nothing
    void forgetRunning(ChildId child);
    void generateMissing(ChildId child);
    void generate(ChildId child, std::size_t style);
    bool generating(ChildId child) const;
    void changed() const {
        if (listener_) listener_();
    }

    IAvatarStore& store_;
    const std::vector<std::unique_ptr<IAvatarStyle>> styles_;
    IModelDownloader& downloader_;
    ITaskRunner& downloads_;
    ITaskRunner& generation_;
    const std::string modelFolder_;
    Listener listener_;
    // Shared with the worker threads
    const std::shared_ptr<std::atomic<bool>> cancel_ = std::make_shared<std::atomic<bool>>(false);

    std::vector<ModelState> models_;  // As styles_
    // Counted up when a child's photo changes, so that late results are dropped
    std::map<ChildId, std::uint64_t> versions_;
    std::set<std::pair<ChildId, std::size_t>> running_;  // Of the current photo
    std::map<ChildId, std::set<std::size_t>> failed_;    // Styles that could not
};

}  // namespace littletales::avatar
