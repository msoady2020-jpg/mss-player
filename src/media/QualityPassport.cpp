#include "mss/media/QualityPassport.h"

#include <algorithm>
#include <cstdio>

#include "mss/media/AudioChain.h"

namespace mss::media {
namespace {

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string formatBitrate(int64_t bitrate) {
    if (bitrate <= 0) return "unknown";
    char buffer[32];
    if (bitrate >= 1000000) {
        std::snprintf(buffer, sizeof buffer, "%.1f Mb/s", static_cast<double>(bitrate) / 1e6);
    } else {
        std::snprintf(buffer, sizeof buffer, "%lld kb/s", static_cast<long long>(bitrate / 1000));
    }
    return buffer;
}

std::string formatSize(int64_t bytes) {
    if (bytes <= 0) return "unknown";
    char buffer[32];
    if (bytes >= 1024LL * 1024LL * 1024LL) {
        std::snprintf(buffer, sizeof buffer, "%.2f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    } else {
        std::snprintf(buffer, sizeof buffer, "%.0f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    }
    return buffer;
}

std::string resolutionClassFor(int height) {
    if (height >= 1700) return "4K";
    if (height >= 1000) return "1080p";
    if (height >= 700) return "720p";
    if (height > 0) return "SD";
    return "unknown";
}

bool knownCodec(const std::string& codec) {
    static const std::vector<std::string> known{"h264", "hevc", "h265", "av1", "vp9", "vp8", "mpeg4", "mpeg2video", "theora"};
    const std::string value = lower(codec);
    return std::any_of(known.begin(), known.end(), [&](const std::string& candidate) {
        return value.find(candidate) != std::string::npos;
    });
}

}  // namespace

Passport buildPassport(const MediaInfo& info, const PassportContext& context) {
    Passport passport;
    passport.resolutionClass = resolutionClassFor(info.height);
    passport.resolution = std::to_string(info.width) + "x" + std::to_string(info.height);
    passport.videoCodec = info.videoCodec.empty() ? "unknown" : info.videoCodec;
    passport.audioCodec = info.audioCodec.empty() ? "unknown" : info.audioCodec;
    passport.container = info.container;
    passport.pixelFormat = info.pixelFormat;
    passport.colorPrimaries = info.colorPrimaries;
    passport.colorTransfer = info.colorTransfer;
    passport.fps = info.fps;
    passport.bitrate = info.bitrate;
    passport.sizeBytes = info.sizeBytes;
    passport.durationSec = info.durationSec;
    passport.hdr = info.hdr10 || info.hlg || info.dolbyVision;

    for (const auto& track : info.tracks) {
        if (track.type == TrackType::Audio) ++passport.audioTracks;
        if (track.type == TrackType::Subtitle) ++passport.subtitleTracks;
    }
    if (passport.audioTracks == 0 && info.hasAudio) passport.audioTracks = 1;

    int compatibility = 100;
    if (!knownCodec(info.videoCodec)) compatibility -= 25;
    if (passport.hdr && context.softwareRendering) compatibility -= 25;
    if (passport.hdr && !context.hardwareDecode) compatibility -= 10;
    if (context.displayHeight > 0 && info.height > context.displayHeight * 2) compatibility -= 15;
    if (info.bitDepth > 8 && !context.hardwareDecode) compatibility -= 10;
    if (info.width <= 0 || info.height <= 0) compatibility = 40;
    passport.compatibility = std::clamp(compatibility, 0, 100);

    if (passport.compatibility >= 85) {
        passport.verdict = "plays natively";
    } else if (passport.compatibility >= 60) {
        passport.verdict = passport.hdr ? "plays with tone mapping" : "plays, some settings need care";
    } else {
        passport.verdict = "may stutter on this machine";
    }

    passport.facts.push_back("resolution: " + passport.resolution + " (" + passport.resolutionClass + ")");
    passport.facts.push_back("video: " + passport.videoCodec + " · " + formatBitrate(info.bitrate));
    if (info.fps > 0) {
        char fps[32];
        std::snprintf(fps, sizeof fps, "%.3f fps", info.fps);
        passport.facts.push_back("frame rate: " + std::string(fps));
    }
    passport.facts.push_back("audio: " + passport.audioCodec + (info.hasAudio ? "" : " (none)"));
    if (!info.pixelFormat.empty()) passport.facts.push_back("pixel format: " + info.pixelFormat);
    if (info.bitDepth > 0) passport.facts.push_back("bit depth: " + std::to_string(info.bitDepth) + "-bit");
    if (passport.hdr) {
        std::string kind = "HDR";
        if (info.dolbyVision) kind = "Dolby Vision";
        else if (info.hdr10) kind = "HDR10";
        else if (info.hlg) kind = "HLG";
        if (!info.colorTransfer.empty()) kind += " · " + info.colorTransfer;
        passport.facts.push_back(kind);
    } else if (!info.colorTransfer.empty()) {
        passport.facts.push_back("transfer: " + info.colorTransfer);
    }
    if (!info.colorPrimaries.empty()) passport.facts.push_back("primaries: " + info.colorPrimaries);
    passport.facts.push_back("tracks: " + std::to_string(passport.audioTracks) + " audio, " +
                             std::to_string(passport.subtitleTracks) + " subtitle");
    passport.facts.push_back("size: " + formatSize(info.sizeBytes));
    passport.facts.push_back("compatibility: " + std::to_string(passport.compatibility) + "/100 — " + passport.verdict);

    if (info.height > 0 && info.height < 1080) {
        passport.suggestions.push_back("automatic upscaling and sharpening will be used on open");
    }
    if (passport.hdr) {
        passport.suggestions.push_back("HDR tone mapping: keep it on for this file");
    }
    if (context.displayHeight > 0 && info.height > context.displayHeight * 2) {
        passport.suggestions.push_back("the file is far larger than this display; expect a heavy decode");
    }
    if (!knownCodec(info.videoCodec)) {
        passport.suggestions.push_back("unusual codec: software decoding is the safe choice");
    }
    if (passport.audioTracks > 1) {
        passport.suggestions.push_back("several audio tracks: pick the one you want once and it is remembered");
    }
    if (passport.subtitleTracks > 1) {
        passport.suggestions.push_back("several subtitle tracks: the preferred language is remembered per series");
    }
    if (info.bitDepth > 8) {
        passport.suggestions.push_back("10-bit source: hardware decoding keeps the colours and the frame rate");
    }
    if (passport.suggestions.empty()) {
        passport.suggestions.push_back("nothing to change: the default settings fit this file");
    }
    return passport;
}

std::string Passport::toText() const {
    std::string text = "MSS Quality Passport\n";
    text += "file: " + resolution + " · " + resolutionClass + " · " + videoCodec + "\n";
    text += "\nFacts\n";
    for (const auto& fact : facts) text += "  - " + fact + "\n";
    text += "\nSuggested settings\n";
    for (const auto& suggestion : suggestions) text += "  - " + suggestion + "\n";
    return text;
}

}  // namespace mss::media
