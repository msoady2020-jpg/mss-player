#include "mss/media/Toolbox.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>

namespace mss::media {
namespace {

std::string extensionOf(const std::string& path) {
    const auto slash = path.find_last_of("/\\");
    const auto dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return {};
    return path.substr(dot);
}

std::string stemOf(const std::string& path) {
    const auto slash = path.find_last_of("/\\");
    const auto dot = path.find_last_of('.');
    const size_t nameStart = slash == std::string::npos ? 0 : slash + 1;
    if (dot == std::string::npos || dot < nameStart) return path.substr(nameStart);
    return path.substr(nameStart, dot - nameStart);
}

std::string parentOf(const std::string& path) {
    const auto slash = path.find_last_of("/\\");
    if (slash == std::string::npos) return {};
    return path.substr(0, slash + 1);
}

std::string sanitize(std::string name) {
    for (char& c : name) {
        if (static_cast<unsigned char>(c) < 32) c = ' ';
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            c = '_';
        }
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
    return name;
}

std::string number(int index, int width) {
    char buffer[16];
    std::snprintf(buffer, sizeof buffer, "%0*d", width, index);
    return buffer;
}

}  // namespace

std::string toolboxTaskName(ToolboxTask task) {
    switch (task) {
        case ToolboxTask::Convert: return "convert";
        case ToolboxTask::ExtractAudio: return "extract-audio";
        case ToolboxTask::ExtractFrames: return "extract-frames";
        case ToolboxTask::ContactSheet: return "contact-sheet";
        case ToolboxTask::SubtitleFix: return "subtitle-fix";
        case ToolboxTask::IntegrityCheck: return "integrity-check";
    }
    return "unknown";
}

std::vector<std::string> buildToolboxArgs(const ToolboxRequest& request) {
    std::vector<std::string> args{"-hide_banner", "-nostdin", "-y"};
    if (request.task != ToolboxTask::IntegrityCheck) args.push_back("-progress");
    if (request.task != ToolboxTask::IntegrityCheck) args.push_back("pipe:1");

    switch (request.task) {
        case ToolboxTask::Convert:
            args.insert(args.end(), {"-i", request.input, "-c:v", "libx264", "-preset", "medium", "-crf", "20",
                                     "-c:a", "aac", "-b:a", "192k", request.output});
            break;
        case ToolboxTask::ExtractAudio:
            args.insert(args.end(), {"-i", request.input, "-vn", "-c:a", request.audioFormat == "flac" ? "flac" : "libmp3lame",
                                     request.output});
            break;
        case ToolboxTask::ExtractFrames:
            args.insert(args.end(), {"-i", request.input, "-vf", "fps=1/5", request.output});
            break;
        case ToolboxTask::ContactSheet: {
            const int frames = std::clamp(request.frames, 1, 64);
            const int columns = std::clamp(request.columns, 1, 12);
            const int rows = (frames + columns - 1) / columns;
            char filter[256];
            std::snprintf(filter, sizeof filter, "fps=1/10,scale=320:-1,tile=%dx%d:padding=6:margin=6", columns, rows);
            args.insert(args.end(), {"-i", request.input, "-vf", filter, "-frames:v", "1", request.output});
            break;
        }
        case ToolboxTask::SubtitleFix:
            args.insert(args.end(), {"-i", request.input});
            if (std::fabs(request.subtitleShiftSec) > 0.001) {
                char shift[64];
                std::snprintf(shift, sizeof shift, "%.3f", request.subtitleShiftSec);
                args.insert(args.end(), {"-itsoffset", shift});
            }
            args.insert(args.end(), {"-c:s", "srt", request.output});
            break;
        case ToolboxTask::IntegrityCheck:
            args.insert(args.end(), {"-v", "error", "-i", request.input, "-f", "null", "-"});
            break;
    }
    return args;
}

double parseFfmpegProgress(const std::string& line, double durationSec, bool& done) {
    done = false;
    const std::string trimmed = line;
    if (trimmed.rfind("progress=", 0) == 0) {
        if (trimmed.find("end") != std::string::npos) done = true;
        return -1.0;
    }
    const std::string key = "out_time_us=";
    const auto at = trimmed.find(key);
    if (at == std::string::npos || durationSec <= 0.0) return -1.0;
    const std::string value = trimmed.substr(at + key.size());
    try {
        const double micros = std::stod(value);
        return std::clamp(micros / 1e6 / durationSec, 0.0, 1.0);
    } catch (...) {
        return -1.0;
    }
}

std::vector<RenamePlanItem> planBatchRename(const std::vector<std::string>& paths, const std::string& prefix,
                                            int startIndex, bool keepExtension) {
    std::vector<RenamePlanItem> plan;
    const int width = std::max(2, static_cast<int>(std::to_string(paths.size() + static_cast<size_t>(std::max(0, startIndex))).size()));
    std::set<std::string> taken;
    int index = std::max(0, startIndex);
    for (const auto& path : paths) {
        RenamePlanItem item;
        item.from = path;
        const std::string ext = keepExtension ? extensionOf(path) : std::string();
        const std::string name = sanitize(prefix + " " + number(index, width)) + ext;
        item.to = parentOf(path) + name;
        if (taken.count(item.to) > 0) item.collision = true;
        taken.insert(item.to);
        plan.push_back(item);
        ++index;
    }
    return plan;
}

}  // namespace mss::media
