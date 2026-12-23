#include "mss/media/HwDecPolicy.h"

#include <algorithm>
#include <cctype>

#include "mss/core/Str.h"

namespace mss::media {

std::string HwDecPolicy::mpvValue(HwDecMode mode) {
    switch (mode) {
        case HwDecMode::Auto: return "auto";
        case HwDecMode::D3D11: return "d3d11va";
        case HwDecMode::DXVA2: return "dxva2";
        case HwDecMode::NvDec: return "nvdec";
        case HwDecMode::Vulkan: return "vulkan";
        case HwDecMode::Off: return "no";
        default: return "auto-safe";
    }
}

bool HwDecPolicy::isSoftware(const std::string& active) {
    const std::string value = str::toLower(active);
    return value.empty() || value == "no" || value == "none" || value == "software";
}

bool HwDecPolicy::isHardware(const std::string& active) {
    if (isSoftware(active)) return false;
    const std::string value = str::toLower(active);
    return value.find("d3d11") != std::string::npos || value.find("dxva") != std::string::npos ||
           value.find("nvdec") != std::string::npos || value.find("cuda") != std::string::npos ||
           value.find("vaapi") != std::string::npos || value.find("videotoolbox") != std::string::npos ||
           value.find("vulkan") != std::string::npos || value.find("mediacodec") != std::string::npos;
}

HwDecAction HwDecPolicy::decide(const HwDecState& state) {
    if (state.requested == HwDecMode::Off) return HwDecAction::Keep;
    if (isHardware(state.active)) return HwDecAction::Keep;
    if (!state.hardwareAttempted) return HwDecAction::Keep;

    // Hardware was requested but the decoder reported software.
    if (state.requested != HwDecMode::AutoSafe && state.failures == 0) return HwDecAction::RetryAutoSafe;
    if (!state.allowSoftwareFallback) return HwDecAction::ReportFailure;
    return HwDecAction::FallbackToSoftware;
}

HwDecAction HwDecPolicy::decideOnError(const HwDecState& state, const std::string& errorText) {
    const std::string text = str::toLower(errorText);
    const bool decoderFailure = text.find("hardware decoder") != std::string::npos ||
                                text.find("failed to initialize") != std::string::npos ||
                                text.find("device creation failed") != std::string::npos ||
                                text.find("d3d11") != std::string::npos || text.find("dxva") != std::string::npos;
    if (!decoderFailure) return HwDecAction::Keep;
    if (state.requested != HwDecMode::AutoSafe && state.failures == 0) return HwDecAction::RetryAutoSafe;
    if (!state.allowSoftwareFallback) return HwDecAction::ReportFailure;
    return HwDecAction::FallbackToSoftware;
}

std::string HwDecPolicy::describe(const std::string& active) {
    if (isSoftware(active)) return "software (CPU)";
    const std::string value = str::toLower(active);
    if (value.find("d3d11") != std::string::npos) return "Direct3D 11";
    if (value.find("dxva") != std::string::npos) return "DXVA2";
    if (value.find("nvdec") != std::string::npos || value.find("cuda") != std::string::npos) return "NVDEC";
    if (value.find("vaapi") != std::string::npos) return "VA-API";
    if (value.find("videotoolbox") != std::string::npos) return "VideoToolbox";
    if (value.find("vulkan") != std::string::npos) return "Vulkan Video";
    return active.empty() ? "unknown" : active;
}

}  // namespace mss::media
