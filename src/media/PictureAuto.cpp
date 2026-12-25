#include "mss/media/PictureAuto.h"

#include <algorithm>

namespace mss::media {

MachineBudget budgetFor(int gpuTier, int logicalCores, long long ramMb) {
    MachineBudget budget;
    const bool tiny = logicalCores > 0 && logicalCores <= 2;
    const bool lowRam = ramMb > 0 && ramMb < 4096;
    if (gpuTier >= 3) {
        budget.sharpenCeiling = 75;
        budget.extraStages = true;
    } else if (gpuTier == 2) {
        budget.sharpenCeiling = 70;
        budget.extraStages = !tiny && !lowRam;
    } else if (gpuTier == 1) {
        budget.sharpenCeiling = 65;
        budget.extraStages = false;
    } else {
        // Unknown hardware is treated as the weakest machine, and the weakest
        // machine still gets a sharpen strong enough to see: the four stage passes
        // held 25 fps with zero dropped frames on a software rasterizer, so the
        // chain is not what costs frames, and a timid default is the failure the
        // user actually complained about.
        budget.sharpenCeiling = 60;
        budget.extraStages = false;
    }
    if (tiny || lowRam) {
        budget.extraStages = false;
        budget.sharpenCeiling = std::min(budget.sharpenCeiling, 60);
    }
    return budget;
}

namespace {
void applyExtraStages(PictureDecision& decision, const MachineBudget& budget) {
    if (!budget.extraStages) return;
    decision.deband = true;
    decision.debandAmount = 30;
    decision.denoise = true;
    decision.denoiseAmount = 15;
}
}  // namespace

PictureDecision decidePicture(int videoWidth, int videoHeight, int screenWidth, int screenHeight,
                              AutoUpscaleMode mode, MachineBudget budget) {
    PictureDecision decision;
    if (mode == AutoUpscaleMode::Off) {
        decision.reason = "off";
        return decision;
    }
    if (videoHeight <= 0) {
        decision.reason = "unknown";
        return decision;
    }

    // The display is the reference; a 720p file on a 1080p screen is still a
    // stretch, but a 720p file in a small window is not.
    const int reference = screenHeight > 0 ? screenHeight : 1080;

    if (mode == AutoUpscaleMode::Always) {
        decision.sharpen = true;
        decision.sharpenAmount = videoHeight < 720 ? 45 : 30;
        decision.reason = "forced";
        return decision;
    }

    if (videoHeight < 720) {
        decision.sharpen = true;
        // The bigger the stretch, the more the edges need help.
        const double ratio = static_cast<double>(reference) / static_cast<double>(std::max(1, videoHeight));
        // A soft source needs a sharpen he can see, not one he can measure: at
        // 360p on a 1080p screen this lands in the sixties, which is where the
        // difference stops being a caption and starts being obvious.
        decision.sharpenAmount = static_cast<int>(std::clamp(45.0 + (ratio - 1.5) * 15.0, 45.0,
                                                             static_cast<double>(budget.sharpenCeiling)));
        applyExtraStages(decision, budget);
        decision.reason = "low";
        return decision;
    }
    if (videoHeight < reference / 2) {
        decision.sharpen = true;
        decision.sharpenAmount = std::min(30, budget.sharpenCeiling);
        applyExtraStages(decision, budget);
        decision.reason = "scaled";
        return decision;
    }
    if (videoHeight < 1080) {
        // 720p..1079p on a 1080p screen: sharpening is enough, shaders are not.
        decision.sharpen = true;
        decision.sharpenAmount = 20;
        decision.reason = "sharp-only";
        return decision;
    }
    decision.reason = "hd";
    return decision;
}

}  // namespace mss::media
