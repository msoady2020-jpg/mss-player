#pragma once

#include <string>
#include <utility>
#include <vector>

namespace mss::media {

// The local toolbox: every operation is a plain ffmpeg command line, built here
// so the arguments can be unit-tested instead of assembled in the UI.
enum class ToolboxTask { Convert, ExtractAudio, ExtractFrames, ContactSheet, SubtitleFix, IntegrityCheck };

struct ToolboxRequest {
    ToolboxTask task = ToolboxTask::Convert;
    std::string input;
    std::string output;
    std::string format = "mp4";     // Convert: container/format
    std::string audioFormat = "mp3";  // ExtractAudio
    int frames = 12;                // ContactSheet: how many stills
    int columns = 4;                // ContactSheet: grid width
    std::string subtitleEncoding = "utf-8";  // SubtitleFix
    double subtitleShiftSec = 0.0;           // SubtitleFix
};

std::string toolboxTaskName(ToolboxTask task);

// ffmpeg arguments for the task (without the executable itself).
std::vector<std::string> buildToolboxArgs(const ToolboxRequest& request);

// ffmpeg -progress output: "out_time_us=1500000" and "progress=continue|end".
// Returns the fraction 0..1, or a negative value when the line carries no
// position information. `done` is set when ffmpeg reports the end.
double parseFfmpegProgress(const std::string& line, double durationSec, bool& done);

// Batch rename with a preview: the caller shows old -> new and only then applies.
struct RenamePlanItem {
    std::string from;
    std::string to;
    bool collision = false;
};

std::vector<RenamePlanItem> planBatchRename(const std::vector<std::string>& paths, const std::string& prefix,
                                            int startIndex, bool keepExtension);

}  // namespace mss::media
