#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mss::media {

// Generates and caches poster frames and seek-bar previews with ffmpeg.
// Thumbnails are content-addressed by path + timestamp + width, so moving the
// library does not produce stale images.
class Thumbnailer {
public:
    Thumbnailer() = default;
    Thumbnailer(std::string ffmpegPath, std::string cacheDir)
        : ffmpegPath_(std::move(ffmpegPath)), cacheDir_(std::move(cacheDir)) {}

    void setFfmpegPath(std::string path) { ffmpegPath_ = std::move(path); }
    void setCacheDir(std::string dir) { cacheDir_ = std::move(dir); }
    [[nodiscard]] const std::string& cacheDir() const { return cacheDir_; }
    [[nodiscard]] bool available() const;

    // Returns the cached file path, generating it on first use. Empty on failure.
    std::string thumbnail(const std::string& mediaPath, double atSec, int width = 320);

    // Evenly spaced previews for the seek bar. Failures are skipped.
    std::vector<std::string> previewStrip(const std::string& mediaPath, double durationSec, int count = 20,
                                          int width = 160);

    static std::string cacheKey(const std::string& path, double atSec, int width);
    static uint64_t fnv1a(const std::string& text);
    static std::string locate(const std::string& preferredDir = {});

    // Removes cached files older than `keepDays`. Returns the number removed.
    int pruneCache(int keepDays);

private:
    std::string ffmpegPath_;
    std::string cacheDir_;
};

}  // namespace mss::media
