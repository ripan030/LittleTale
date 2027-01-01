#pragma once

#include <QUrl>
#include <QtGlobal>

#include <functional>
#include <memory>

namespace littletales {

// Plays one sound at a time
class IAudioPlayer {
public:
    virtual ~IAudioPlayer() = default;
    virtual void play(const QUrl& sound) = 0;  // Stops what was playing
    virtual void stop() = 0;
    virtual void pause() = 0;
    virtual void resume() = 0;

    // Called when a sound reaches its end, and when one cannot be played. Never
    // from inside a call to the player.
    std::function<void()> ended;
    std::function<void()> failed;
    // Called while a sound plays, with how far it has got in milliseconds. It
    // may be called from inside a call to the player.
    std::function<void(qint64)> positioned;
};

// Chooses Qt Multimedia's backend. Call before the first player is made.
void useSteadyAudioBackend();

// With Qt Multimedia
std::unique_ptr<IAudioPlayer> makeAudioPlayer();

}  // namespace littletales
