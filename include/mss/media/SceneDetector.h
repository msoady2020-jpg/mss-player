#pragma once

#include <string>
#include <vector>

#include "mss/core/Types.h"

namespace mss::media {

struct SceneMarker {
    double timeSec = 0.0;
    double score = 0.0;
};

// Scene Navigator backend: ffmpeg scene-change detection turned into chapter
// markers, so the user can jump between shots instead of guessing.
class SceneDetector {
public:
    SceneDetector() = default;
    explicit SceneDetector(std::string ffmpegPath) : ffmpegPath_(std::move(ffmpegPath)) {}

    void setFfmpegPath(std::string path) { ffmpegPath_ = std::move(path); }
    [[nodiscard]] bool available() const;

    [[nodiscard]] std::vector<SceneMarker> detect(const std::string& mediaPath, double threshold = 0.35,
                                                  int maxScenes = 240) const;

    // Parses ffmpeg's showinfo log lines ("pts_time:12.345 ... scene_score=0.42").
    static std::vector<SceneMarker> parseShowInfo(const std::string& logText);
    static std::vector<Chapter> toChapters(const std::vector<SceneMarker>& markers);

private:
    std::string ffmpegPath_;
};

}  // namespace mss::media
