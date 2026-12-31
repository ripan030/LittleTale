#pragma once

#include <QQuickImageProvider>
#include <QTemporaryDir>

#include <memory>
#include <string>
#include <vector>

#include "avatar/avatar_service.h"
#include "avatar/file_avatar_store.h"
#include "qt_avatar_view.h"
#include "qt_task_runner.h"

namespace littletales {

// A file's SHA-256 in lower-case hexadecimal, or empty if it cannot be read
std::string fileSha256(const std::string& path);

// The folder beside the story database. Empty for a library kept in memory.
std::string avatarFolderFor(const std::string& databasePath);

// The avatar feature, put together for the window
class AvatarFeature {
public:
    // With an empty folder a temporary one is used, so that the profiles of a
    // library kept in memory never show a real child's picture
    AvatarFeature(const std::string& folder,
                  std::vector<std::unique_ptr<avatar::IAvatarStyle>> styles,
                  std::unique_ptr<avatar::IModelDownloader> downloader);
    // Cancels a download and waits for what is running
    ~AvatarFeature();

    // With the styles and downloader the program ships with. Without
    // `mayDownload` nothing is ever fetched.
    static std::unique_ptr<AvatarFeature> standard(const std::string& folder, bool mayDownload);

    avatar::AvatarService& service() { return *service_; }
    QtAvatarView& view() { return *view_; }
    // For QML's "image://avatar/<child>/<photo or style>", which "round/" before
    // the child cuts to a circle, and "image://avatar/round/picked/<path>" for a
    // file not yet kept. The engine owns it.
    QQuickImageProvider* makeImageProvider() const;
    // Waits for the workers and hands their results back
    void finishWork();

private:
    // Each member may use the ones above it
    const std::unique_ptr<QTemporaryDir> temporary_;
    const std::string folder_;
    avatar::FileAvatarStore store_;
    const std::unique_ptr<avatar::IModelDownloader> downloader_;
    QtTaskRunner downloads_;  // Apart, so that a download holds nothing else up
    QtTaskRunner generation_;
    std::unique_ptr<avatar::AvatarService> service_;
    std::unique_ptr<QtAvatarView> view_;
};

}  // namespace littletales
