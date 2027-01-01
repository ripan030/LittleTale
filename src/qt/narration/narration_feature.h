#pragma once

#include <QQmlEngine>
#include <QTemporaryDir>

#include <functional>
#include <memory>
#include <string>

#include "narration/qt_narration_view.h"
#include "narration/store.h"
#include "repository/story_repository.h"

namespace littletales {

// The folder beside the story database. Empty for a library kept in memory.
std::string narrationFolderFor(const std::string& databasePath);

// Reads a story as narration needs it
StorySource storiesIn(const IStoryRepository& repository);

// Narration, put together for the window
class NarrationFeature {
public:
    // With an empty folder a temporary one is used. The source must stay usable
    // for as long as this lives.
    NarrationFeature(const std::string& folder, narration::Config config,
                     std::unique_ptr<narration::ISpeechEngine> engine,
                     std::unique_ptr<narration::IVoiceModel> voice,
                     std::unique_ptr<IAudioPlayer> player, StorySource source);
    // Stops what is running and waits for it
    ~NarrationFeature() = default;

    // With sherpa-onnx and the voice the program ships for. Null, with the
    // reason in `error`, if the config cannot be used. Without `mayDownload`
    // nothing is ever fetched.
    static std::unique_ptr<NarrationFeature> standard(const std::string& folder,
                                                      const std::string& rootFolder,
                                                      const IStoryRepository& repository,
                                                      bool mayDownload, std::string& error);

    narration::NarrationService& service() { return *service_; }
    QtNarrationView& view() { return *view_; }
    // Makes `Narration`, and the screens that use it, ready to load
    void addTo(QQmlEngine& engine);
    // At start: drops the audio of stories that are gone, and goes on with the
    // rest. Does nothing if the library cannot be read.
    void reconcile(const IStoryRepository& repository);

private:
    // Each member may use the ones above it. The context is first, so that news
    // still on its way when the rest is gone is dropped with it.
    const std::unique_ptr<QTemporaryDir> temporary_;
    QObject context_;
    narration::FileNarrationStore store_;
    const std::unique_ptr<narration::ISpeechEngine> engine_;
    const std::unique_ptr<narration::IVoiceModel> voice_;
    const std::unique_ptr<IAudioPlayer> player_;
    std::unique_ptr<narration::NarrationService> service_;
    std::unique_ptr<QtNarrationView> view_;
};

}  // namespace littletales
