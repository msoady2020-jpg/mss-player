#pragma once

#include <string>

#include "mss/core/Types.h"

namespace mss::media {

struct ProbeResult {
    bool ok = false;
    MediaInfo info;
    std::string error;
};

// Reads container and stream metadata with ffprobe. The parser is pure and
// unit-tested against real ffprobe output; the runner only adds the process call.
class MediaProbe {
public:
    MediaProbe() = default;
    explicit MediaProbe(std::string ffprobePath) : ffprobePath_(std::move(ffprobePath)) {}

    void setFfprobePath(std::string path) { ffprobePath_ = std::move(path); }
    [[nodiscard]] const std::string& ffprobePath() const { return ffprobePath_; }
    [[nodiscard]] bool available() const;

    [[nodiscard]] ProbeResult probe(const std::string& path) const;

    // Pure: turns `ffprobe -print_format json -show_format -show_streams` output
    // into a MediaInfo. Never throws; a malformed document yields ok=false.
    static ProbeResult parseJson(const std::string& json, const std::string& path);

    // Locates ffprobe beside the executable, in the given directory, or on PATH.
    static std::string locate(const std::string& preferredDir = {});

private:
    std::string ffprobePath_;
};

}  // namespace mss::media
