#include "avatar/curl_model_downloader.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>

#include <curl/curl.h>

namespace littletales::avatar {

namespace {

namespace fs = std::filesystem;

struct Transfer {
    std::FILE* file;
    std::uint64_t left;  // Bytes still expected
    const std::atomic<bool>* cancel;
};

std::size_t store(char* data, std::size_t size, std::size_t count, void* user) {
    auto& transfer = *static_cast<Transfer*>(user);
    const std::size_t bytes = size * count;
    // Returning less than was given stops the transfer
    if (*transfer.cancel || bytes > transfer.left) return 0;
    transfer.left -= bytes;
    return std::fwrite(data, 1, bytes, transfer.file);
}

int progress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return *static_cast<Transfer*>(user)->cancel ? 1 : 0;
}

struct CloseFile {
    void operator()(std::FILE* file) const { std::fclose(file); }
};

}  // namespace

bool CurlModelDownloader::installed(const ModelSpec& model, const std::string& folder) const {
    std::error_code error;
    const auto size = fs::file_size(folder + "/" + model.file, error);
    return !error && size == model.bytes;
}

bool CurlModelDownloader::download(const ModelSpec& model, const std::string& folder,
                                   const std::atomic<bool>& cancel, std::string& error) {
    const std::string path = folder + "/" + model.file;
    if (installed(model, folder) && sha256_(path) == model.sha256) return true;

    const std::string part = path + ".part";
    std::error_code ignored;
    fs::create_directories(folder, ignored);
    const auto failed = [&](const std::string& why) {
        fs::remove(part, ignored);
        error = why;
        return false;
    };
    if (cancel) return failed("Cancelled.");

    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(),
                                                                   curl_easy_cleanup);
    std::unique_ptr<std::FILE, CloseFile> file(std::fopen(part.c_str(), "wb"));
    if (!curl || !file) return failed("The model could not be saved.");

    Transfer transfer{file.get(), model.bytes, &cancel};
    curl_easy_setopt(curl.get(), CURLOPT_URL, model.url.c_str());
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
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, progress);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &transfer);

    const CURLcode code = curl_easy_perform(curl.get());
    const bool written = std::fclose(file.release()) == 0;
    if (cancel) return failed("Cancelled.");
    if (code != CURLE_OK) return failed(curl_easy_strerror(code));
    if (!written) return failed("The model could not be saved.");
    if (transfer.left != 0 || sha256_(part) != model.sha256) {
        return failed("The downloaded model is not the expected file.");
    }
    std::error_code renamed;
    fs::rename(part, path, renamed);
    return renamed ? failed("The model could not be saved.") : true;
}

}  // namespace littletales::avatar
