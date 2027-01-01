#include "narration/narration_feature.h"

#include <QCryptographicHash>
#include <QFile>

#include <filesystem>

#include "narration/sherpa/sherpa_engine.h"
#include "narration/voice_model.h"

namespace littletales {

namespace {

std::string sha256Of(const std::string& path) {
    QFile file(QString::fromStdString(path));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) return {};
    return hash.result().toHex().toStdString();
}

}  // namespace

std::string narrationFolderFor(const std::string& databasePath) {
    if (databasePath.empty() || databasePath == ":memory:") return {};
    const auto parent = std::filesystem::path(databasePath).parent_path();
    return (parent.empty() ? std::filesystem::path(".") : parent).string() + "/narration";
}

StorySource storiesIn(const IStoryRepository& repository) {
    return [&repository](narration::StoryId id) -> std::optional<narration::StoryText> {
        const auto found = repository.getStoryById(id);
        if (!found.ok || !found.value) return std::nullopt;
        narration::StoryText text{id, found.value->child_id,
                                  found.value->status == StoryStatus::COMPLETED, {}};
        for (const auto& chapter : found.value->chapters) {
            text.chapters.push_back({chapter.title, chapter.paragraphs});
        }
        return text;
    };
}

NarrationFeature::NarrationFeature(const std::string& folder, narration::Config config,
                                   std::unique_ptr<narration::ISpeechEngine> engine,
                                   std::unique_ptr<narration::IVoiceModel> voice,
                                   std::unique_ptr<IAudioPlayer> player, StorySource source)
    : temporary_(folder.empty() ? std::make_unique<QTemporaryDir>() : nullptr),
      store_(temporary_ ? temporary_->path().toStdString() : folder),
      engine_(std::move(engine)),
      voice_(std::move(voice)),
      player_(std::move(player)),
      service_(std::make_unique<narration::NarrationService>(
          std::move(config), store_, *engine_, *voice_,
          [this](std::function<void()> news) {
              QMetaObject::invokeMethod(&context_, std::move(news), Qt::QueuedConnection);
          })),
      view_(std::make_unique<QtNarrationView>(*service_, *player_, std::move(source))) {}

std::unique_ptr<NarrationFeature> NarrationFeature::standard(const std::string& folder,
                                                             const std::string& rootFolder,
                                                             const IStoryRepository& repository,
                                                             bool mayDownload,
                                                             std::string& error) {
    auto config = narration::loadConfig(rootFolder + "/config/narration.json", error);
    if (!config) return nullptr;
    narration::VoiceSpec spec = narration::kokoroVoice();
    if (!mayDownload) spec.url.clear();
    // A library kept in memory has no folder, and so no voice from before
    auto voice = std::make_unique<narration::DownloadedVoice>(
        folder.empty() ? std::string("/nonexistent/narration-voice") : folder + "/model", spec,
        sha256Of);
    auto engine = std::make_unique<narration::SherpaEngine>(voice->path());
    return std::make_unique<NarrationFeature>(folder, std::move(*config), std::move(engine),
                                              std::move(voice), makeAudioPlayer(),
                                              storiesIn(repository));
}

void NarrationFeature::addTo(QQmlEngine& engine) {
    qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Narration", view_.get());
    // Narration's screens are in a folder of their own, from where the app's
    // module is found only by name, among what is built into the program
    engine.addImportPath("qrc:/");
}

void NarrationFeature::reconcile(const IStoryRepository& repository) {
    const auto profiles = repository.listChildProfiles();
    if (!profiles.ok) return;
    std::vector<narration::StoryId> live;
    for (const auto& profile : profiles.value) {
        const auto stories = repository.getCompletedStoriesByChild(profile.id);
        if (!stories.ok) return;  // An incomplete list would remove good audio
        for (const auto& story : stories.value) live.push_back(story.id);
    }
    service_->reconcile(live);
}

}  // namespace littletales
