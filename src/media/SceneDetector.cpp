#include "mss/media/SceneDetector.h"

#include <cstdio>
#include <sstream>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"
#include "mss/core/Process.h"
#include "mss/core/Str.h"

namespace mss::media {
namespace {

double parseAfter(const std::string& line, const std::string& key) {
    const size_t pos = line.find(key);
    if (pos == std::string::npos) return -1.0;
    size_t begin = pos + key.size();
    while (begin < line.size() && (line[begin] == ' ' || line[begin] == '=' || line[begin] == ':')) ++begin;
    size_t end = begin;
    while (end < line.size() && (std::isdigit(static_cast<unsigned char>(line[end])) || line[end] == '.' ||
                                 line[end] == '-')) {
        ++end;
    }
    double value = 0.0;
    return str::toDouble(line.substr(begin, end - begin), value) ? value : -1.0;
}

}  // namespace

bool SceneDetector::available() const { return !ffmpegPath_.empty() && fs::isRegularFile(ffmpegPath_); }

std::vector<SceneMarker> SceneDetector::parseShowInfo(const std::string& logText) {
    std::vector<SceneMarker> markers;
    std::istringstream stream(logText);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.find("pts_time:") == std::string::npos) continue;
        const double time = parseAfter(line, "pts_time");
        if (time < 0.0) continue;
        double score = parseAfter(line, "scene_score");
        if (score < 0.0) score = parseAfter(line, "scene");
        SceneMarker marker;
        marker.timeSec = time;
        marker.score = score > 0.0 ? score : 0.0;
        markers.push_back(marker);
    }
    return markers;
}

std::vector<SceneMarker> SceneDetector::detect(const std::string& mediaPath, double threshold, int maxScenes) const {
    std::vector<SceneMarker> markers;
    if (!available() || mediaPath.empty()) return markers;
    if (threshold <= 0.0 || threshold >= 1.0) threshold = 0.35;

    char filter[160];
    std::snprintf(filter, sizeof filter, "select='gt(scene,%.3f)',showinfo", threshold);
    const ProcessResult process = runProcess({ffmpegPath_, "-hide_banner", "-nostats", "-i", mediaPath, "-filter:v",
                                              filter, "-f", "null", "-"});
    if (!process.started) {
        logWarn("scene", "ffmpeg could not start for scene detection");
        return markers;
    }
    markers = parseShowInfo(process.output);

    // Scene detection reports the frame after each cut; drop near-duplicates.
    std::vector<SceneMarker> filtered;
    for (const auto& marker : markers) {
        if (!filtered.empty() && marker.timeSec - filtered.back().timeSec < 0.4) continue;
        filtered.push_back(marker);
        if (static_cast<int>(filtered.size()) >= maxScenes) break;
    }
    return filtered;
}

std::vector<Chapter> SceneDetector::toChapters(const std::vector<SceneMarker>& markers) {
    std::vector<Chapter> chapters;
    chapters.push_back(Chapter{"Start", 0.0});
    int index = 1;
    for (const auto& marker : markers) {
        if (marker.timeSec < 1.0) continue;
        Chapter chapter;
        char title[32];
        std::snprintf(title, sizeof title, "Scene %d", index++);
        chapter.title = title;
        chapter.startSec = marker.timeSec;
        chapters.push_back(chapter);
    }
    return chapters;
}

}  // namespace mss::media
