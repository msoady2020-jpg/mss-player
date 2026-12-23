#include "mss/media/PictureAuto.h"

#include <algorithm>

namespace mss::media {

PictureDecision decidePicture(int videoWidth, int videoHeight, int screenWidth, int screenHeight,
                              AutoUpscaleMode mode, bool allowShaders) {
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
        decision.upscale = true;
        decision.sharpen = true;
        decision.sharpenAmount = videoHeight < 720 ? 45 : 30;
        decision.reason = "forced";
        return decision;
    }

    if (videoHeight < 720) {
        decision.upscale = allowShaders;
        decision.sharpen = true;
        // The bigger the stretch, the more the edges need help.
        const double ratio = static_cast<double>(reference) / static_cast<double>(std::max(1, videoHeight));
        decision.sharpenAmount = static_cast<int>(std::clamp(35.0 + (ratio - 1.5) * 12.0, 35.0, 70.0));
        decision.reason = "low";
        return decision;
    }
    if (videoHeight < reference / 2) {
        decision.upscale = allowShaders;
        decision.sharpen = true;
        decision.sharpenAmount = 30;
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
