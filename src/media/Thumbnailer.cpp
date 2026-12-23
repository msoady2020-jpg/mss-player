#include "mss/media/Thumbnailer.h"

#include <cstdio>
#include <filesystem>
#include <sstream>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"
#include "mss/core/Process.h"
#include "mss/core/Str.h"
#include "mss/core/Time.h"

namespace mss::media {

uint64_t Thumbnailer::fnv1a(const std::string& text) {
    uint64_t hash = 1469598103934665603ULL;
    for (const char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string Thumbnailer::cacheKey(const std::string& path, double atSec, int width) {
    char buffer[96];
    std::snprintf(buffer, sizeof buffer, "%.2f_%d", atSec, width);
    const std::string seed = path + "|" + buffer;
    char hex[32];
    std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(fnv1a(seed)));
    return hex;
}

std::string Thumbnailer::locate(const std::string& preferredDir) {
    return findExecutable("ffmpeg", preferredDir);
}

bool Thumbnailer::available() const { return !ffmpegPath_.empty() && fs::isRegularFile(ffmpegPath_); }

std::string Thumbnailer::thumbnail(const std::string& mediaPath, double atSec, int width) {
    if (cacheDir_.empty() || mediaPath.empty()) return {};
    if (width < 32) width = 32;
    if (width > 1920) width = 1920;
    if (atSec < 0.0) atSec = 0.0;

    fs::ensureDirectory(cacheDir_);
    const std::string target = fs::join(cacheDir_, cacheKey(mediaPath, atSec, width) + ".jpg");
    if (fs::isRegularFile(target) && fs::fileSize(target) > 0) return target;

    if (!available()) return {};

    char position[32];
    std::snprintf(position, sizeof position, "%.3f", atSec);
    const std::string scale = "scale=" + std::to_string(width) + ":-2";
    const ProcessResult process = runProcess({ffmpegPath_, "-hide_banner", "-loglevel", "error", "-ss", position,
                                              "-i", mediaPath, "-frames:v", "1", "-vf", scale, "-q:v", "4", "-y",
                                              target});
    if (!process.started || process.exitCode != 0 || !fs::isRegularFile(target) || fs::fileSize(target) == 0) {
        logWarn("thumb", "thumbnail generation failed for " + mediaPath);
        return {};
    }
    return target;
}

std::vector<std::string> Thumbnailer::previewStrip(const std::string& mediaPath, double durationSec, int count,
                                                   int width) {
    std::vector<std::string> frames;
    if (durationSec <= 0.0 || count <= 0) return frames;
    frames.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const double at = durationSec * (static_cast<double>(i) + 0.5) / static_cast<double>(count);
        const std::string frame = thumbnail(mediaPath, at, width);
        if (!frame.empty()) frames.push_back(frame);
    }
    return frames;
}

int Thumbnailer::pruneCache(int keepDays) {
    if (cacheDir_.empty() || keepDays <= 0) return 0;
    const int64_t cutoff = timeutil::nowUnix() - static_cast<int64_t>(keepDays) * 86400;
    int removed = 0;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(fs::fromUtf8(cacheDir_), ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string path = fs::toUtf8(it->path());
        if (fs::modifiedTime(path) / 10000000LL < cutoff) {
            if (fs::removeFile(path)) ++removed;
        }
    }
    return removed;
}

}  // namespace mss::media
