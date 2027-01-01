#include "narration/qt_narration_view.h"

#include <QFile>

#include "narration/sentences.h"

namespace littletales {

using narration::AudioState;
using narration::ModelState;
using narration::RequestResult;

QtNarrationView::QtNarrationView(narration::NarrationService& service, IAudioPlayer& player,
                                 StorySource source)
    : service_(service), player_(player), source_(std::move(source)) {
    service_.setListener([this] { update(); });
    player_.ended = [this] { onSoundEnded(); };
    player_.failed = [this] { onSoundFailed(); };
    player_.positioned = [this](qint64 position) { onSoundPosition(position); };
}

void QtNarrationView::update() {
    ++revision_;
    emit changed();
}

QVariantList QtNarrationView::tones() const {
    QVariantList tones;
    for (const auto& tone : service_.config().tones) {
        tones.append(QVariantMap{{"id", QString::fromStdString(tone.id)},
                                 {"label", QString::fromStdString(tone.label)},
                                 {"description", QString::fromStdString(tone.description)}});
    }
    return tones;
}

QVariantMap QtNarrationView::info(qlonglong story) const {
    const auto status = service_.status(story);
    const auto* tone = service_.config().tone(status.tone);
    const QString toneLabel = tone ? QString::fromStdString(tone->label) : QString();
    const auto of = [&toneLabel](const char* state, const char* label, const QString& note,
                       const char* icon, bool enabled) {
        return QVariantMap{{"state", state},
                           {"label", label},
                           {"note", note},
                           {"icon", QString("qrc:/LittleTales/narration/icons/%1.svg").arg(icon)},
                           {"enabled", enabled},
                           {"tone", toneLabel}};
    };
    switch (status.state) {
        case AudioState::None: return of("none", "Play", {}, "speaker", true);
        case AudioState::Waiting:
            if (service_.modelState() == ModelState::Downloading) {
                return of("getting", "Getting",
                          QString("Getting the voice: %1%").arg(service_.downloadPercent()),
                          "clock", false);
            }
            if (service_.modelState() != ModelState::Installed) {
                return of("downloadFailed", "Try again", "Voice was not downloaded", "warning",
                          true);
            }
            return of("waiting", "Waiting", "Waiting its turn", "clock", false);
        case AudioState::Making:
            return of("making", "Making",
                      QString("%1 of %2 chapters").arg(status.chaptersDone).arg(status.chapters),
                      "clock", false);
        case AudioState::Ready: return of("ready", "Play", toneLabel, "sound", true);
        case AudioState::Failed:
            return of("failed", "Try again", "Audio was not made", "warning", true);
    }
    return {};
}

void QtNarrationView::press(qlonglong story, const QString& title, const QString& theme) {
    const QString state = info(story).value("state").toString();
    if (state == "ready") {
        listen(story, title, theme);
    } else if (state == "none") {
        choosing_ = story;
        update();
    } else if (state == "downloadFailed") {
        service_.downloadModel();
    } else if (state == "failed") {
        if (service_.modelState() == ModelState::Installed) service_.retry(story);
        else service_.downloadModel();
    }
}

void QtNarrationView::choose(const QString& tone) {
    const narration::StoryId id = choosing_;
    if (id == 0) return;
    choosing_ = 0;
    ask(id, tone);
}

void QtNarrationView::ask(qlonglong id, const QString& tone) {
    player_.stop();
    if (const auto story = source_(id)) {
        if (service_.request(*story, tone.toStdString()) == RequestResult::NeedsModel) {
            pending_ = {id, tone.toStdString()};
        }
    }
    update();
}

void QtNarrationView::cancel() {
    choosing_ = 0;
    player_.stop();
    update();
}

void QtNarrationView::download() {
    if (!pending_) return;
    const auto [id, tone] = *pending_;
    pending_.reset();
    service_.downloadModel();
    if (const auto story = source_(id)) service_.request(*story, tone);
    update();
}

void QtNarrationView::notNow() {
    pending_.reset();
    update();
}

void QtNarrationView::hear(const QString& tone) {
    if (!service_.config().tone(tone.toStdString())) return;
    player_.play(QUrl("qrc:/LittleTales/narration/sounds/" + tone + ".wav"));
}

void QtNarrationView::listen(narration::StoryId story, const QString& title,
                             const QString& theme) {
    auto files = service_.audio(story);
    auto text = service_.text(story);
    if (files.empty() || files.size() != text.size()) return;
    listening_ = story;
    title_ = title;
    theme_ = theme;
    files_ = std::move(files);
    text_ = std::move(text);
    jump(1);
}

void QtNarrationView::jump(int chapter) {
    if (listening_ == 0 || chapter < 1 || chapter > chapterCount()) return;
    chapter_ = chapter;
    paused_ = false;
    ended_ = false;
    times_ = service_.times(listening_, chapter);
    show({});
    const QString file = QString::fromStdString(files_[chapter - 1]);
    unplayable_ = !QFile::exists(file);
    if (unplayable_) player_.stop();
    else player_.play(QUrl::fromLocalFile(file));
    emit playbackChanged();
}

void QtNarrationView::togglePause() {
    if (listening_ == 0 || ended_ || unplayable_) return;
    paused_ = !paused_;
    if (paused_) player_.pause();
    else player_.resume();
    emit playbackChanged();
}

void QtNarrationView::playAgain() { jump(1); }

void QtNarrationView::leave() {
    if (listening_ == 0) return;
    player_.stop();
    listening_ = 0;
    files_.clear();
    text_.clear();
    times_.clear();
    show({});
    chapter_ = 0;
    emit playbackChanged();
}

// A tone's sample ends here too, and is nothing to act on
void QtNarrationView::onSoundEnded() {
    if (listening_ == 0 || paused_ || ended_ || unplayable_) return;
    if (chapter_ < chapterCount()) {
        jump(chapter_ + 1);
    } else {
        ended_ = true;
        show({});
        emit playbackChanged();
    }
}

void QtNarrationView::onSoundFailed() {
    if (listening_ == 0) return;
    unplayable_ = true;
    show({});
    player_.stop();
    emit playbackChanged();
}

// The last sentence to have begun: it stays until the next one starts
void QtNarrationView::onSoundPosition(qint64 position) {
    if (listening_ == 0 || ended_ || unplayable_ || paused_) return;
    const narration::SentenceTime* heard = nullptr;
    for (const auto& time : times_) {
        if (time.start > position) break;
        heard = &time;
    }
    show(heard ? find(*heard) : Spoken{});
}

QtNarrationView::Spoken QtNarrationView::find(const narration::SentenceTime& time) const {
    const auto& paragraphs = text_[chapter_ - 1].paragraphs;
    if (time.paragraph >= static_cast<int>(paragraphs.size())) return {};
    const auto parts = narration::sentences(paragraphs[time.paragraph]);
    if (time.sentence >= static_cast<int>(parts.size())) return {};
    int start = 0;
    for (int i = 0; i < time.sentence; ++i) {
        start += static_cast<int>(QString::fromStdString(parts[i]).size()) + 1;  // And its space
    }
    const auto length = QString::fromStdString(parts[time.sentence]).size();
    return {time.paragraph, start, start + static_cast<int>(length)};
}

void QtNarrationView::show(const Spoken& spoken) {
    if (spoken == spoken_) return;
    spoken_ = spoken;
    emit spokenChanged();
}

QString QtNarrationView::chapterTitle() const {
    if (chapter_ < 1) return {};
    return QString::fromStdString(text_[chapter_ - 1].title);
}

QStringList QtNarrationView::paragraphs() const {
    QStringList paragraphs;
    if (chapter_ < 1) return paragraphs;
    for (const auto& paragraph : text_[chapter_ - 1].paragraphs) {
        paragraphs << QString::fromStdString(narration::tidied(paragraph));
    }
    return paragraphs;
}

}  // namespace littletales
