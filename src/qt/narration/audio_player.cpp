#include "narration/audio_player.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QMediaDevices>
#include <QMediaPlayer>

namespace littletales {

namespace {

class QtAudioPlayer final : public IAudioPlayer {
public:
    QtAudioPlayer() {
        player_.setAudioOutput(&output_);
        // Queued, so that the next sound is not started from inside the signal
        QObject::connect(&player_, &QMediaPlayer::mediaStatusChanged, &player_,
                         [this](QMediaPlayer::MediaStatus status) {
                             if (status == QMediaPlayer::EndOfMedia && ended) ended();
                         }, Qt::QueuedConnection);
        QObject::connect(&player_, &QMediaPlayer::errorOccurred, &player_,
                         [this] { if (failed) failed(); }, Qt::QueuedConnection);
        // Not queued, so that no news of the last sound arrives during the next
        QObject::connect(&player_, &QMediaPlayer::positionChanged, &player_,
                         [this](qint64 position) { if (positioned) positioned(position); });
    }
    void play(const QUrl& sound) override {
        player_.stop();
        if (!hasOutput()) {
            reportNoOutput();
            return;
        }
        player_.setSource(sound);
        player_.play();
    }
    void stop() override { player_.stop(); }
    void pause() override { player_.pause(); }
    void resume() override {
        if (hasOutput()) player_.play();
        else reportNoOutput();
    }

private:
    // Qt 6.4's FFmpeg backend crashes if it plays with nowhere to send sound
    static bool hasOutput() { return !QMediaDevices::audioOutputs().isEmpty(); }
    void reportNoOutput() {
        QMetaObject::invokeMethod(&player_, [this] { if (failed) failed(); },
                                  Qt::QueuedConnection);
    }

    QAudioOutput output_;
    QMediaPlayer player_;
};

}  // namespace

void useSteadyAudioBackend() {
    // The GStreamer backend of Qt 6.4 can crash when a player is destroyed.
    // Where the FFmpeg one is missing, Qt takes what there is.
    if (!qEnvironmentVariableIsSet("QT_MEDIA_BACKEND")) qputenv("QT_MEDIA_BACKEND", "ffmpeg");
}

std::unique_ptr<IAudioPlayer> makeAudioPlayer() {
    useSteadyAudioBackend();
    return std::make_unique<QtAudioPlayer>();
}

}  // namespace littletales
