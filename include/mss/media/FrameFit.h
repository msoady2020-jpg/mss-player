#pragma once

#include <string>

namespace mss::media {

// Black bars: ffmpeg's cropdetect prints "crop=1920:800:0:140", and the player
// can use that to zoom past the bars or to keep subtitles inside the picture.
struct CropRect {
    int width = 0;
    int height = 0;
    int x = 0;
    int y = 0;

    [[nodiscard]] bool valid() const { return width > 0 && height > 0; }
};

CropRect parseCropdetect(const std::string& log);
// How much of the frame height is bars, 0..1.
double verticalBarFraction(const CropRect& crop, int videoHeight);
// True when the bars are worth removing (more than 4% of the height).
bool barsWorthCropping(const CropRect& crop, int videoHeight);

// Subtitle placement: keep the text inside the visible picture instead of
// letting it fall into the black bar or off the bottom edge.
int clampSubtitleTop(int desiredTop, int textHeight, int frameTop, int frameBottom);

}  // namespace mss::media
