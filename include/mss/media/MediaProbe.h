#pragma once

#include <string>

#include "mss/core/Types.h"

namespace mss::media {

struct ProbeResult {
    bool ok = false;
    MediaInfo info;
    std::string error;
};

// Reads container and stream metadata. The parsers are pure and unit-tested
// against real output; the runner only adds the process call.
//
// ffprobe is the detailed source. When only ffmpeg.exe is shipped, the same
// facts come from `ffmpeg -i`, whose header lists container, duration and every
// stream, so the packaged folder does not need both binaries.
class MediaProbe {
public:
    MediaProbe() = default;
    explicit MediaProbe(std::string ffprobePath) : ffprobePath_(std::move(ffprobePath)) {}

    void setFfprobePath(std::string path) { ffprobePath_ = std::move(path); }
    void setFfmpegPath(std::string path) { ffmpegPath_ = std::move(path); }
    [[nodiscard]] const std::string& ffprobePath() const { return ffprobePath_; }
    [[nodiscard]] const std::string& ffmpegPath() const { return ffmpegPath_; }

    // True when either helper can read a file.
    [[nodiscard]] bool available() const;

    [[nodiscard]] ProbeResult probe(const std::string& path) const;

    // Pure: turns `ffprobe -print_format json -show_format -show_streams` output
    // into a MediaInfo. Never throws; a malformed document yields ok=false.
    static ProbeResult parseJson(const std::string& json, const std::string& path);

    // Pure: turns the header `ffmpeg -i` prints into a MediaInfo.
    static ProbeResult parseFfmpegText(const std::string& text, const std::string& path);

    // Locates ffprobe beside the executable, in the given directory, or on PATH.
    static std::string locate(const std::string& preferredDir = {});

private:
    std::string ffprobePath_;
    std::string ffmpegPath_;
};

}  // namespace mss::media
