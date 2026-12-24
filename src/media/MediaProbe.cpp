#include "mss/media/MediaProbe.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

#include "mss/core/Fs.h"
#include "mss/core/Json.h"
#include "mss/core/Log.h"
#include "mss/core/Process.h"
#include "mss/core/Str.h"

namespace mss::media {
namespace {

TrackType trackTypeFromName(const std::string& name) {
    if (name == "video") return TrackType::Video;
    if (name == "audio") return TrackType::Audio;
    if (name == "subtitle") return TrackType::Subtitle;
    return TrackType::Unknown;
}

double parseFps(const std::string& value) {
    const size_t slash = value.find('/');
    if (slash == std::string::npos) {
        double fps = 0.0;
        return str::toDouble(value, fps) ? fps : 0.0;
    }
    double numerator = 0.0;
    double denominator = 0.0;
    if (!str::toDouble(value.substr(0, slash), numerator)) return 0.0;
    if (!str::toDouble(value.substr(slash + 1), denominator) || denominator <= 0.0) return 0.0;
    return numerator / denominator;
}

std::string tagValue(const JsonValue& tags, const char* key) {
    if (!tags.isObject()) return {};
    const JsonValue* value = tags.find(key);
    if (!value) return {};
    return value->asString();
}

double parseClock(const std::string& text) {
    double seconds = 0.0;
    for (const auto& part : str::split(text, ':')) {
        double value = 0.0;
        if (!str::toDouble(str::trim(part), value)) return 0.0;
        seconds = seconds * 60.0 + value;
    }
    return seconds;
}

// "1280x720 [SAR 1:1 DAR 16:9]" -> 1280, 720. Skips the SAR/DAR pairs.
bool findResolution(const std::string& line, int& width, int& height) {
    for (size_t i = 0; i + 2 < line.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(line[i]))) continue;
        size_t x = i;
        while (x < line.size() && std::isdigit(static_cast<unsigned char>(line[x]))) ++x;
        if (x >= line.size() || line[x] != 'x') continue;
        size_t end = x + 1;
        while (end < line.size() && std::isdigit(static_cast<unsigned char>(line[end]))) ++end;
        if (end == x + 1) continue;
        const int w = std::atoi(line.substr(i, x - i).c_str());
        const int h = std::atoi(line.substr(x + 1, end - x - 1).c_str());
        if (w >= 16 && h >= 16) {
            width = w;
            height = h;
            return true;
        }
        i = end;
    }
    return false;
}

std::string tokenAfter(const std::string& line, size_t from) {
    const size_t start = line.find_first_not_of(' ', from);
    if (start == std::string::npos) return {};
    size_t end = start;
    while (end < line.size() && line[end] != ' ' && line[end] != ',' && line[end] != '(') ++end;
    return line.substr(start, end - start);
}

// Longest first: "yuv420p10le" must win over "yuv420p".
const char* const kPixelFormats[] = {"yuv420p10le", "yuv420p12le", "yuv422p10le", "yuv444p10le", "p010le",
                                     "p016le",       "yuvj420p",    "yuv420p",     "yuv422p",    "yuv444p",
                                     "nv12",         "nv16",        "rgb24",       "bgr24",      "gray",
                                     "gbrp"};

}  // namespace

std::string MediaProbe::locate(const std::string& preferredDir) {
    return findExecutable("ffprobe", preferredDir);
}

bool MediaProbe::available() const {
    return (!ffprobePath_.empty() && fs::isRegularFile(ffprobePath_)) ||
           (!ffmpegPath_.empty() && fs::isRegularFile(ffmpegPath_));
}

ProbeResult MediaProbe::parseJson(const std::string& json, const std::string& path) {
    ProbeResult result;
    result.info.path = path;

    auto parsed = JsonValue::parse(json);
    if (!parsed) {
        result.error = "ffprobe output is not valid JSON: " + parsed.error().message;
        return result;
    }
    const JsonValue& root = parsed.value();
    if (!root.isObject()) {
        result.error = "ffprobe output is not an object";
        return result;
    }

    if (const JsonValue* format = root.find("format"); format && format->isObject()) {
        result.info.container = format->stringAt("format_name");
        result.info.durationSec = format->numberAt("duration", 0.0);
        result.info.bitrate = format->intAt("bit_rate", 0);
        result.info.sizeBytes = format->intAt("size", 0);
        if (const JsonValue* tags = format->find("tags")) {
            result.info.title = tagValue(*tags, "title");
        }
    }

    const JsonValue* streams = root.find("streams");
    if (streams && streams->isArray()) {
        for (const auto& stream : streams->items()) {
            if (!stream.isObject()) continue;
            const std::string codecType = stream.stringAt("codec_type");
            const TrackType type = trackTypeFromName(codecType);
            TrackInfo track;
            track.type = type;
            track.id = static_cast<int>(stream.intAt("index", -1));
            track.codec = stream.stringAt("codec_name");
            track.bitrate = stream.intAt("bit_rate", 0);
            if (const JsonValue* disposition = stream.find("disposition"); disposition && disposition->isObject()) {
                track.isDefault = disposition->intAt("default", 0) != 0;
                track.forced = disposition->intAt("forced", 0) != 0;
                track.hearingImpaired = disposition->intAt("hearing_impaired", 0) != 0;
            }
            if (const JsonValue* tags = stream.find("tags"); tags && tags->isObject()) {
                track.lang = tagValue(*tags, "language");
                track.title = tagValue(*tags, "title");
            }
            track.selected = track.isDefault;

            if (type == TrackType::Video && !result.info.hasVideo) {
                result.info.hasVideo = true;
                result.info.width = static_cast<int>(stream.intAt("width", 0));
                result.info.height = static_cast<int>(stream.intAt("height", 0));
                result.info.fps = parseFps(stream.stringAt("r_frame_rate"));
                if (result.info.fps <= 0.0) result.info.fps = parseFps(stream.stringAt("avg_frame_rate"));
                result.info.videoCodec = stream.stringAt("codec_name");
                result.info.pixelFormat = stream.stringAt("pix_fmt");
                result.info.colorPrimaries = stream.stringAt("color_primaries");
                result.info.colorTransfer = stream.stringAt("color_transfer");
                result.info.colorSpace = stream.stringAt("color_space");
                result.info.bitDepth = static_cast<int>(stream.intAt("bits_per_raw_sample", 8));
                if (result.info.bitDepth <= 8) {
                    const std::string pixFmt = result.info.pixelFormat;
                    if (pixFmt.find("10le") != std::string::npos || pixFmt.find("10be") != std::string::npos) {
                        result.info.bitDepth = 10;
                    } else if (pixFmt.find("12le") != std::string::npos) {
                        result.info.bitDepth = 12;
                    }
                }
                const std::string transfer = str::toLower(result.info.colorTransfer);
                result.info.hdr10 = transfer == "smpte2084" || transfer == "arib-std-b67";
                result.info.hlg = transfer == "arib-std-b67";
                result.info.dolbyVision = result.info.videoCodec.find("dvhe") != std::string::npos ||
                                           result.info.videoCodec.find("dovi") != std::string::npos;
                if (const JsonValue* sideData = stream.find("side_data_list"); sideData && sideData->isArray()) {
                    for (const auto& item : sideData->items()) {
                        if (item.stringAt("side_data_type").find("DOVI") != std::string::npos) {
                            result.info.dolbyVision = true;
                        }
                    }
                }
                if (const JsonValue* rotation = stream.find("tags"); rotation && rotation->isObject()) {
                    int rotate = 0;
                    if (str::toInt(tagValue(*rotation, "rotate"), rotate)) result.info.rotation = rotate;
                }
            } else if (type == TrackType::Audio) {
                if (!result.info.hasAudio) {
                    result.info.hasAudio = true;
                    result.info.audioCodec = track.codec;
                    result.info.audioChannels = static_cast<int>(stream.intAt("channels", 0));
                    const std::string rate = stream.stringAt("sample_rate");
                    if (!rate.empty()) result.info.audioSampleRate = rate;
                }
                track.channels = static_cast<int>(stream.intAt("channels", 0));
            }
            result.info.tracks.push_back(track);
        }
    }

    if (result.info.durationSec <= 0.0) {
        if (const JsonValue* streamsList = root.find("streams"); streamsList && streamsList->isArray()) {
            for (const auto& stream : streamsList->items()) {
                const double duration = stream.numberAt("duration", 0.0);
                if (duration > result.info.durationSec) result.info.durationSec = duration;
            }
        }
    }
    if (result.info.sizeBytes <= 0) result.info.sizeBytes = fs::fileSize(path);

    result.ok = result.info.hasVideo || result.info.hasAudio;
    if (!result.ok) result.error = "no audio or video stream found";
    return result;
}

ProbeResult MediaProbe::parseFfmpegText(const std::string& text, const std::string& path) {
    ProbeResult result;
    result.info.path = path;

    std::istringstream stream(text);
    std::string raw;
    while (std::getline(stream, raw)) {
        const std::string line = str::trim(raw);
        if (line.rfind("Input #", 0) == 0) {
            const size_t from = line.find(", from ");
            const std::string head = from == std::string::npos ? line : line.substr(0, from);
            const size_t comma = head.find(", ");
            if (comma != std::string::npos) result.info.container = str::trim(head.substr(comma + 2));
            continue;
        }
        if (line.rfind("Duration:", 0) == 0) {
            const size_t comma = line.find(',');
            const size_t length = comma == std::string::npos ? std::string::npos : comma - 9;
            result.info.durationSec = parseClock(str::trim(line.substr(9, length)));
            const size_t rate = line.find("bitrate: ");
            if (rate != std::string::npos) {
                const size_t space = line.find(' ', rate + 9);
                double kbps = 0.0;
                const std::string value =
                    line.substr(rate + 9, space == std::string::npos ? std::string::npos : space - rate - 9);
                if (str::toDouble(value, kbps)) result.info.bitrate = static_cast<int64_t>(kbps * 1000.0);
            }
            continue;
        }
        if (line.rfind("Stream #", 0) != 0) continue;

        const size_t videoAt = line.find("Video: ");
        const size_t audioAt = line.find("Audio: ");
        const size_t subtitleAt = line.find("Subtitle: ");
        size_t markerAt = std::string::npos;
        TrackType type = TrackType::Unknown;
        if (videoAt != std::string::npos) {
            markerAt = videoAt;
            type = TrackType::Video;
        } else if (audioAt != std::string::npos) {
            markerAt = audioAt;
            type = TrackType::Audio;
        } else if (subtitleAt != std::string::npos) {
            markerAt = subtitleAt;
            type = TrackType::Subtitle;
        }
        if (markerAt == std::string::npos) continue;

        TrackInfo track;
        track.type = type;
        track.isDefault = line.find("(default)") != std::string::npos;
        track.selected = track.isDefault;
        // "Stream #0:1[0x2](und): Audio: aac ..." - the language sits in the
        // parenthesis that precedes the stream type.
        const size_t open = line.rfind('(', markerAt);
        if (open != std::string::npos) {
            const size_t close = line.find(')', open);
            if (close != std::string::npos) {
                const std::string code = line.substr(open + 1, close - open - 1);
                if (code.size() == 3 && std::isalpha(static_cast<unsigned char>(code[0])) &&
                    std::isalpha(static_cast<unsigned char>(code[1]))) {
                    track.lang = code;
                }
            }
        }
        track.codec = tokenAfter(line, markerAt + 7);

        if (type == TrackType::Video && !result.info.hasVideo) {
            result.info.hasVideo = true;
            result.info.videoCodec = track.codec;
            findResolution(line, result.info.width, result.info.height);
            const size_t fpsAt = line.find(" fps");
            if (fpsAt != std::string::npos) {
                size_t start = fpsAt;
                while (start > 0 && (std::isdigit(static_cast<unsigned char>(line[start - 1])) ||
                                     line[start - 1] == '.')) {
                    --start;
                }
                double fps = 0.0;
                if (str::toDouble(line.substr(start, fpsAt - start), fps)) result.info.fps = fps;
            }
            for (const char* candidate : kPixelFormats) {
                if (line.find(candidate) != std::string::npos) {
                    result.info.pixelFormat = candidate;
                    break;
                }
            }
            if (result.info.pixelFormat.find("12le") != std::string::npos) {
                result.info.bitDepth = 12;
            } else if (result.info.pixelFormat.find("10le") != std::string::npos) {
                result.info.bitDepth = 10;
            }
            if (line.find("smpte2084") != std::string::npos) {
                result.info.colorTransfer = "smpte2084";
                result.info.hdr10 = true;
            } else if (line.find("arib-std-b67") != std::string::npos) {
                result.info.colorTransfer = "arib-std-b67";
                result.info.hdr10 = true;
                result.info.hlg = true;
            }
            if (line.find("bt2020") != std::string::npos) {
                result.info.colorPrimaries = "bt2020";
            } else if (line.find("bt709") != std::string::npos) {
                result.info.colorPrimaries = "bt709";
            }
        } else if (type == TrackType::Audio) {
            if (!result.info.hasAudio) {
                result.info.hasAudio = true;
                result.info.audioCodec = track.codec;
                const size_t hz = line.find(" Hz");
                if (hz != std::string::npos) {
                    size_t start = hz;
                    while (start > 0 && std::isdigit(static_cast<unsigned char>(line[start - 1]))) --start;
                    result.info.audioSampleRate = line.substr(start, hz - start);
                }
                int channels = 0;
                if (line.find("mono") != std::string::npos) {
                    channels = 1;
                } else if (line.find("stereo") != std::string::npos) {
                    channels = 2;
                } else if (line.find("5.1") != std::string::npos) {
                    channels = 6;
                } else if (line.find("7.1") != std::string::npos) {
                    channels = 8;
                } else {
                    const size_t word = line.find(" channels");
                    if (word != std::string::npos) {
                        size_t start = word;
                        while (start > 0 && std::isdigit(static_cast<unsigned char>(line[start - 1]))) --start;
                        int value = 0;
                        if (str::toInt(line.substr(start, word - start), value)) channels = value;
                    }
                }
                result.info.audioChannels = channels;
            }
            track.channels = result.info.audioChannels;
        }
        result.info.tracks.push_back(track);
    }

    if (result.info.sizeBytes <= 0) result.info.sizeBytes = fs::fileSize(path);
    result.ok = result.info.hasVideo || result.info.hasAudio;
    if (!result.ok) result.error = "no audio or video stream found";
    return result;
}

ProbeResult MediaProbe::probe(const std::string& path) const {
    ProbeResult result;
    result.info.path = path;
    if (!fs::isRegularFile(path)) {
        result.error = "file not found: " + path;
        return result;
    }

    const bool haveFfprobe = !ffprobePath_.empty() && fs::isRegularFile(ffprobePath_);
    if (haveFfprobe) {
        const ProcessResult process = runProcess({ffprobePath_, "-v", "quiet", "-print_format", "json",
                                                  "-show_format", "-show_streams", "-i", path});
        if (process.started) {
            if (process.exitCode == 0 || process.output.find("\"streams\"") != std::string::npos) {
                return parseJson(process.output, path);
            }
            logWarn("probe", "ffprobe failed with exit code " + std::to_string(process.exitCode) + ": " +
                                 str::trim(process.output.substr(0, 300)));
        } else {
            logWarn("probe", "ffprobe could not start: " + process.error);
        }
    }

    // No ffprobe, or it could not read the file: ffmpeg prints the same header.
    if (!ffmpegPath_.empty() && fs::isRegularFile(ffmpegPath_)) {
        const ProcessResult process = runProcess({ffmpegPath_, "-hide_banner", "-i", path});
        if (process.started && process.output.find("Stream #") != std::string::npos) {
            return parseFfmpegText(process.output, path);
        }
        if (!process.started) {
            result.error = process.error;
            return result;
        }
    }

    if (!available()) {
        result.error = "ffprobe not available";
        return result;
    }
    result.error = "the file could not be read by ffprobe or ffmpeg";
    return result;
}

}  // namespace mss::media
