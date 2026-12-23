#include "mss/media/MediaProbe.h"

#include <algorithm>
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

}  // namespace

std::string MediaProbe::locate(const std::string& preferredDir) {
    return findExecutable("ffprobe", preferredDir);
}

bool MediaProbe::available() const { return !ffprobePath_.empty() && fs::isRegularFile(ffprobePath_); }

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

ProbeResult MediaProbe::probe(const std::string& path) const {
    ProbeResult result;
    result.info.path = path;
    if (!fs::isRegularFile(path)) {
        result.error = "file not found: " + path;
        return result;
    }
    if (!available()) {
        result.error = "ffprobe not available";
        return result;
    }
    const ProcessResult process = runProcess({ffprobePath_, "-v", "quiet", "-print_format", "json", "-show_format",
                                              "-show_streams", "-i", path});
    if (!process.started) {
        result.error = process.error;
        return result;
    }
    if (process.exitCode != 0 && process.output.find("\"streams\"") == std::string::npos) {
        result.error = "ffprobe failed with exit code " + std::to_string(process.exitCode);
        logWarn("probe", result.error + ": " + str::trim(process.output.substr(0, 300)));
        return result;
    }
    return parseJson(process.output, path);
}

}  // namespace mss::media
