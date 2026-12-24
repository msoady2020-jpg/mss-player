#include "mss/media/FrameFit.h"

#include <algorithm>

namespace mss::media {
namespace {

int readInt(const std::string& text, size_t start) {
    int value = 0;
    bool any = false;
    for (size_t i = start; i < text.size(); ++i) {
        const char c = text[i];
        if (c >= '0' && c <= '9') {
            value = value * 10 + (c - '0');
            any = true;
        } else if (c == '-') {
            continue;
        } else {
            break;
        }
    }
    return any ? value : 0;
}

}  // namespace

CropRect parseCropdetect(const std::string& log) {
    CropRect crop;
    const auto at = log.rfind("crop=");
    if (at == std::string::npos) return crop;
    size_t cursor = at + 5;
    int values[4] = {0, 0, 0, 0};
    for (int index = 0; index < 4; ++index) {
        values[index] = readInt(log, cursor);
        const auto colon = log.find(':', cursor);
        if (colon == std::string::npos) break;
        cursor = colon + 1;
    }
    crop.width = values[0];
    crop.height = values[1];
    crop.x = values[2];
    crop.y = values[3];
    if (crop.width <= 0 || crop.height <= 0) return CropRect{};
    return crop;
}

double verticalBarFraction(const CropRect& crop, int videoHeight) {
    if (!crop.valid() || videoHeight <= 0) return 0.0;
    const double bars = static_cast<double>(videoHeight - crop.height);
    if (bars <= 0.0) return 0.0;
    return std::clamp(bars / static_cast<double>(videoHeight), 0.0, 1.0);
}

bool barsWorthCropping(const CropRect& crop, int videoHeight) {
    return verticalBarFraction(crop, videoHeight) > 0.04;
}

int clampSubtitleTop(int desiredTop, int textHeight, int frameTop, int frameBottom) {
    const int lowest = frameBottom - textHeight;
    if (lowest < frameTop) return frameTop;  // the picture is shorter than the text
    return std::clamp(desiredTop, frameTop, lowest);
}

}  // namespace mss::media
