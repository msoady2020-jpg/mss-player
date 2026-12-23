#include "mss/adaptive/AdaptiveEngine.h"

#include <algorithm>
#include <sstream>

#include "mss/core/Json.h"
#include "mss/settings/Settings.h"

namespace mss::adaptive {

int AdaptiveEngine::estimateLoad(const MediaLoad& media) {
    if (media.width <= 0 || media.height <= 0) return 0;
    const double fps = media.fps > 0.0 ? media.fps : 24.0;
    const double pixelsPerSecond = static_cast<double>(media.width) * media.height * fps;

    // 1080p24 is the reference load (1.0).
    double load = pixelsPerSecond / (1920.0 * 1080.0 * 24.0);
    if (media.bitDepth > 8) load *= 1.35;
    if (media.hdr) load *= 1.2;
    if (media.videoCodec == "hevc" || media.videoCodec == "h265" || media.videoCodec == "av1") load *= 1.15;
    return std::min(100, static_cast<int>(load * 100.0 / 4.0));  // 4x reference = 100
}

bool AdaptiveEngine::needsHardwareDecode(const MediaLoad& media) {
    return estimateLoad(media) >= 45 || media.width >= 3000 || media.bitDepth > 8;
}

Recommendation AdaptiveEngine::recommend(const HardwareProfile& hardware, const MediaLoad& media) {
    Recommendation result;
    const int load = estimateLoad(media);
    result.estimatedLoad = load;

    const bool weakGpu = hardware.gpu.tier <= 1;
    const bool strongGpu = hardware.gpu.tier >= 3;
    const bool lowRam = hardware.ramMb > 0 && hardware.ramMb < 4096;
    const bool heavyMedia = load >= 60;

    if (lowRam) {
        result.mode = PerfMode::Low;
        result.cacheMb = 192;
        result.heavyStagesAllowed = false;
        result.reasons.push_back("less than 4 GB of memory: low-resource mode, small read-ahead cache");
    } else if (heavyMedia && weakGpu) {
        result.mode = PerfMode::Performance;
        result.cacheMb = 768;
        result.heavyStagesAllowed = false;
        result.reasons.push_back("high-resolution media on an integrated/weak GPU: performance mode, heavy picture stages off");
    } else if (heavyMedia && (strongGpu || hardware.logicalCores >= 8)) {
        result.mode = PerfMode::Quality;
        result.cacheMb = 1024;
        result.heavyStagesAllowed = true;
        result.reasons.push_back("capable GPU with demanding media: quality mode");
    } else if (load <= 25 && hardware.gpu.tier >= 2) {
        result.mode = PerfMode::Quality;
        result.cacheMb = 512;
        result.reasons.push_back("light media on capable hardware: quality mode");
    } else {
        result.mode = PerfMode::Balanced;
        result.cacheMb = 512;
        result.reasons.push_back("balanced defaults for this hardware and media combination");
    }

    if (hardware.gpu.hardwareDecode && (needsHardwareDecode(media) || hardware.gpu.tier >= 2)) {
        result.hwdec = HwDecMode::AutoSafe;
        result.reasons.push_back("hardware decoding requested through " +
                                 (hardware.gpu.backendHint.empty() ? std::string("auto-safe") : hardware.gpu.backendHint));
    } else {
        result.hwdec = HwDecMode::AutoSafe;
        result.reasons.push_back("hardware decoding not confirmed for this GPU; auto-safe will fall back to software");
        result.suggestSoftwareFallback = true;
    }

    if (heavyMedia && hardware.logicalCores > 0 && hardware.logicalCores <= 2) {
        result.reasons.push_back("only two CPU threads available: expect dropped frames on very high bitrate files");
    }
    if (media.hdr && !hardware.gpu.hdrCapable) {
        result.reasons.push_back("HDR media on a display/GPU that may not support it: tone mapping will be needed");
    }
    return result;
}

std::string AdaptiveEngine::describe(const Recommendation& recommendation) {
    std::ostringstream out;
    out << perfModeName(recommendation.mode) << " · hwdec " << hwdecName(recommendation.hwdec)
        << " · load " << recommendation.estimatedLoad << "%";
    if (!recommendation.heavyStagesAllowed) out << " · heavy stages off";
    return out.str();
}

std::string AdaptiveEngine::toJson(const Recommendation& recommendation) {
    JsonValue root = JsonValue::object();
    root["mode"] = JsonValue(perfModeName(recommendation.mode));
    root["hwdec"] = JsonValue(hwdecName(recommendation.hwdec));
    root["heavyStages"] = JsonValue(recommendation.heavyStagesAllowed);
    root["cacheMb"] = JsonValue(recommendation.cacheMb);
    root["load"] = JsonValue(recommendation.estimatedLoad);
    root["softwareFallback"] = JsonValue(recommendation.suggestSoftwareFallback);
    JsonValue reasons = JsonValue::array();
    for (const auto& reason : recommendation.reasons) reasons.push(JsonValue(reason));
    root["reasons"] = reasons;
    return root.dump(2);
}

}  // namespace mss::adaptive
