#include "narration/store.h"

#include <charconv>
#include <filesystem>
#include <fstream>

#include <nlohmann/json.hpp>

namespace littletales::narration {

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

const char* name(JobState state) {
    switch (state) {
        case JobState::Queued: return "queued";
        case JobState::Making: return "making";
        case JobState::Ready: return "ready";
        case JobState::Failed: return "failed";
    }
    return "failed";
}

std::optional<JobState> stateNamed(const std::string& text) {
    for (auto state : {JobState::Queued, JobState::Making, JobState::Ready, JobState::Failed}) {
        if (text == name(state)) return state;
    }
    return std::nullopt;
}

// Whole or not at all
bool write(const std::string& path, const json& content) {
    const std::string part = path + ".part";
    std::error_code error;
    fs::create_directories(fs::path(path).parent_path(), error);
    {
        std::ofstream file(part, std::ios::trunc);
        file << content.dump(1);
        file.close();
        if (!file) return false;
    }
    fs::rename(part, path, error);
    return !error;
}

std::optional<json> read(const std::string& path) {
    std::ifstream file(path);
    if (!file) return std::nullopt;
    auto content = json::parse(file, nullptr, false);
    if (content.is_discarded()) return std::nullopt;
    return content;
}

// The folders within one, for going through while removing some
std::vector<fs::path> foldersIn(const std::string& folder) {
    std::vector<fs::path> found;
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        if (it->is_directory(error)) found.push_back(it->path());
    }
    return found;
}

std::optional<StoryId> storyNamed(const fs::path& folder) {
    const std::string text = folder.filename().string();
    StoryId id = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), id);
    if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return id;
}

}  // namespace

std::string FileNarrationStore::storyFolder(StoryId story) const {
    return folder_ + "/stories/" + std::to_string(story);
}

std::vector<Record> FileNarrationStore::records() const {
    std::vector<Record> found;
    for (const auto& folder : foldersIn(folder_ + "/stories")) {
        const auto story = storyNamed(folder);
        if (!story) continue;
        if (auto record = load(*story)) found.push_back(std::move(*record));
    }
    return found;
}

std::optional<Record> FileNarrationStore::load(StoryId story) const {
    const auto content = read(storyFolder(story) + "/record.json");
    if (!content) return std::nullopt;
    try {
        const json& j = *content;
        const auto state = stateNamed(j.at("state").get<std::string>());
        Record record;
        record.storyId = story;
        record.childId = j.at("child");
        record.tone = j.at("tone");
        const json& voice = j.at("voice");
        record.voice = {voice.at("speaker_id"), voice.at("speed"), voice.at("silence_scale"),
                        voice.at("paragraph_pause"), voice.at("threads")};
        record.job = j.at("job");
        record.chapters = j.at("chapters");
        record.order = j.at("order");
        record.error = j.value("error", "");
        // The job names a folder that may be removed, so it must be a plain name
        if (!state || record.chapters < 1 || record.job.empty() ||
            record.job.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") !=
                std::string::npos) {
            return std::nullopt;
        }
        record.state = *state;
        return record;
    } catch (const json::exception&) {
        return std::nullopt;
    }
}

bool FileNarrationStore::save(const Record& record) {
    const VoiceSettings& v = record.voice;
    return write(storyFolder(record.storyId) + "/record.json",
                 {{"child", record.childId},
                  {"tone", record.tone},
                  {"voice",
                   {{"speaker_id", v.speakerId},
                    {"speed", v.speed},
                    {"silence_scale", v.silenceScale},
                    {"paragraph_pause", v.paragraphPause},
                    {"threads", v.threads}}},
                  {"state", name(record.state)},
                  {"job", record.job},
                  {"chapters", record.chapters},
                  {"order", record.order},
                  {"error", record.error}});
}

bool FileNarrationStore::saveText(StoryId story, const std::vector<ChapterText>& chapters) {
    json content = json::array();
    for (const auto& chapter : chapters) {
        content.push_back({{"title", chapter.title}, {"paragraphs", chapter.paragraphs}});
    }
    return write(storyFolder(story) + "/text.json", content);
}

std::optional<std::vector<ChapterText>> FileNarrationStore::loadText(StoryId story) const {
    const auto content = read(storyFolder(story) + "/text.json");
    if (!content) return std::nullopt;
    try {
        std::vector<ChapterText> chapters;
        for (const auto& item : *content) {
            chapters.push_back({item.at("title"),
                                item.at("paragraphs").get<std::vector<std::string>>()});
        }
        return chapters;
    } catch (const json::exception&) {
        return std::nullopt;
    }
}

std::string FileNarrationStore::makeJobFolder(StoryId story, const std::string& job) {
    const std::string path = storyFolder(story) + "/" + job;
    std::error_code error;
    fs::create_directories(path, error);
    return error ? std::string() : path;
}

std::string FileNarrationStore::chapterPath(StoryId story, const std::string& job,
                                            int number) const {
    return storyFolder(story) + "/" + job + "/chapter_" + std::to_string(number) + ".wav";
}

std::string FileNarrationStore::timesPath(StoryId story, const std::string& job,
                                          int number) const {
    return storyFolder(story) + "/" + job + "/chapter_" + std::to_string(number) + ".times.json";
}

bool FileNarrationStore::saveTimes(StoryId story, const std::string& job, int number,
                                   const std::vector<SentenceTime>& times) {
    json list = json::array();
    for (const auto& time : times) {
        list.push_back({time.paragraph, time.sentence, time.start, time.end});
    }
    return write(timesPath(story, job, number), list);
}

std::vector<SentenceTime> FileNarrationStore::loadTimes(StoryId story, const std::string& job,
                                                        int number) const {
    const auto content = read(timesPath(story, job, number));
    if (!content || !content->is_array()) return {};
    std::vector<SentenceTime> times;
    std::int64_t last = 0;
    for (const auto& entry : *content) {
        if (!entry.is_array() || entry.size() != 4) return {};
        for (const auto& value : entry) {
            if (!value.is_number_integer()) return {};
        }
        const SentenceTime time{entry[0].get<int>(), entry[1].get<int>(),
                                entry[2].get<std::int64_t>(), entry[3].get<std::int64_t>()};
        // In order, and one after another
        if (time.paragraph < 0 || time.sentence < 0 || time.start < last || time.end < time.start) {
            return {};
        }
        last = time.end;
        times.push_back(time);
    }
    return times;
}

bool FileNarrationStore::hasAudio(const Record& record) const {
    std::error_code error;
    for (int n = 1; n <= record.chapters; ++n) {
        const auto size = fs::file_size(chapterPath(record.storyId, record.job, n), error);
        if (error || size == 0) return false;
    }
    return record.chapters > 0;
}

void FileNarrationStore::removeJob(StoryId story, const std::string& job) {
    std::error_code error;
    if (!job.empty()) fs::remove_all(storyFolder(story) + "/" + job, error);
}

void FileNarrationStore::remove(StoryId story) {
    std::error_code error;
    fs::remove_all(storyFolder(story), error);
}

std::string FileNarrationStore::lastTone() const {
    std::ifstream file(folder_ + "/last_tone");
    std::string tone;
    std::getline(file, tone);
    return tone;
}

void FileNarrationStore::saveLastTone(const std::string& tone) {
    std::error_code ignored;
    std::filesystem::create_directories(folder_, ignored);
    std::ofstream(folder_ + "/last_tone") << tone << '\n';
}

void FileNarrationStore::removeAll() {
    std::error_code ignored;
    std::filesystem::remove(folder_ + "/last_tone", ignored);
    std::error_code error;
    fs::remove_all(folder_ + "/stories", error);
}

void FileNarrationStore::removeOrphans() {
    std::error_code error;
    for (const auto& folder : foldersIn(folder_ + "/stories")) {
        const auto story = storyNamed(folder);
        const auto record = story ? load(*story) : std::nullopt;
        if (!record) {
            fs::remove_all(folder, error);
            continue;
        }
        for (const auto& job : foldersIn(folder.string())) {
            if (job.filename().string() != record->job) fs::remove_all(job, error);
        }
    }
}

}  // namespace littletales::narration
