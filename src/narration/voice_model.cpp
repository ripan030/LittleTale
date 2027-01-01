#include "narration/voice_model.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>

#include <curl/curl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

namespace littletales::narration {

namespace {

namespace fs = std::filesystem;

// Written into the unpacked folder last, naming the archive it came from
constexpr const char* kMarker = "/.installed";
constexpr int kDownloaded = 95;  // The rest is checking and unpacking

struct Transfer {
    std::FILE* file;
    std::uint64_t total;
    std::uint64_t got = 0;
    int told = 0;
    const std::function<void(int)>* progress;
    const std::stop_token* stop;
};

std::size_t store(char* data, std::size_t size, std::size_t count, void* user) {
    auto& transfer = *static_cast<Transfer*>(user);
    const std::size_t bytes = size * count;
    // Returning less than was given stops the transfer
    if (transfer.stop->stop_requested() || bytes > transfer.total - transfer.got) return 0;
    transfer.got += bytes;
    const int percent = static_cast<int>(transfer.got * kDownloaded / transfer.total);
    if (percent != transfer.told) (*transfer.progress)(transfer.told = percent);
    return std::fwrite(data, 1, bytes, transfer.file);
}

int stopped(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return static_cast<Transfer*>(user)->stop->stop_requested() ? 1 : 0;
}

// Runs tar, without a shell, ending it if told to stop
bool unpack(const std::string& archive, const std::string& into, const std::stop_token& stop) {
    std::string words[] = {"tar", "-xjf", archive, "-C", into};
    char* args[] = {words[0].data(), words[1].data(), words[2].data(),
                    words[3].data(), words[4].data(), nullptr};
    pid_t tar = 0;
    if (posix_spawnp(&tar, "tar", nullptr, nullptr, args, environ) != 0) return false;
    int status = 0;
    bool ended = false;
    for (;;) {
        const pid_t done = waitpid(tar, &status, WNOHANG);
        if (done == tar) break;
        if (done < 0) return false;
        if (stop.stop_requested() && !ended) {
            kill(tar, SIGTERM);
            ended = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return !ended && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

}  // namespace

VoiceSpec kokoroVoice() {
    return {"https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/"
            "kokoro-multi-lang-v1_0.tar.bz2",
            349894751,
            "554078e536e7f426be00f3bda601307dbc26b3baa3607af962abe61fe167c25c",
            "kokoro-multi-lang-v1_0",
            800'000'000};
}

bool DownloadedVoice::installed() const {
    std::ifstream marker(path() + kMarker);
    std::string sha;
    return marker >> sha && sha == spec_.sha256;
}

bool DownloadedVoice::fetch(const std::string& to, const std::function<void(int)>& progress,
                            const std::stop_token& stop, std::string& error) const {
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(),
                                                                   curl_easy_cleanup);
    const std::unique_ptr<std::FILE, int (*)(std::FILE*)> file(std::fopen(to.c_str(), "wb"),
                                                               std::fclose);
    if (!curl || !file) {
        error = "The voice could not be saved.";
        return false;
    }
    Transfer transfer{file.get(), spec_.bytes, 0, 0, &progress, &stop};
    curl_easy_setopt(curl.get(), CURLOPT_URL, spec_.url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, allowLocalFiles_ ? "https,file" : "https");
    curl_easy_setopt(curl.get(), CURLOPT_REDIR_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 30L);
    // Gives up on a transfer that has all but stopped
    curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME, 60L);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, store);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &transfer);
    curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, stopped);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &transfer);

    const CURLcode code = curl_easy_perform(curl.get());
    if (code != CURLE_OK) {
        error = curl_easy_strerror(code);
        return false;
    }
    if (std::fflush(file.get()) != 0 || transfer.got != spec_.bytes) {
        error = "The voice did not arrive whole.";
        return false;
    }
    return true;
}

bool DownloadedVoice::download(const std::function<void(int)>& progress,
                               const std::stop_token& stop, std::string& error) {
    if (installed()) return true;
    const std::string archive = folder_ + "/voice.part";
    const std::string unpacked = folder_ + "/unpacking";
    std::error_code ignored;
    const auto tidy = [&] {
        fs::remove(archive, ignored);
        fs::remove_all(unpacked, ignored);
    };
    const auto failed = [&](const std::string& why) {
        tidy();
        error = why;
        return false;
    };
    fs::create_directories(folder_, ignored);
    tidy();  // Of an attempt that was cut short
    const auto space = fs::space(folder_, ignored);
    if (!ignored && space.available < spec_.spaceNeeded) {
        return failed("There is not enough free disk space.");
    }
    if (!fetch(archive, progress, stop, error)) return failed(error);
    if (sha256_(archive) != spec_.sha256) {
        return failed("The downloaded voice is not the expected file.");
    }
    if (!fs::create_directory(unpacked, ignored) || !unpack(archive, unpacked, stop)) {
        return failed("The voice could not be unpacked.");
    }
    const std::string inside = unpacked + "/" + spec_.folder;
    {
        std::ofstream marker(inside + kMarker);
        marker << spec_.sha256 << "\n";
        marker.close();
        if (!marker) return failed("The voice could not be unpacked.");
    }
    std::error_code moved;
    fs::remove_all(path(), ignored);
    fs::rename(inside, path(), moved);
    if (moved) return failed("The voice could not be saved.");
    tidy();
    progress(100);
    return true;
}

}  // namespace littletales::narration
