#pragma once

#include <string>

namespace mss::media {

// Automatic picture enhancement: a low-resolution file is sharpened without the
// user having to know what a filter is, a good file is left alone so it keeps the
// GPU to itself. Automatic means automatic and cheap: the sharpen filter and the
// scaler, never the Anime4K shader chain. A user who wants the shaders asks for
// them - "always" - and that is the only mode that turns them on.
enum class AutoUpscaleMode { Auto = 0, Always, Off };

struct PictureDecision {
    bool upscale = false;    // Anime4K shaders on: only ever in "always" mode
    bool sharpen = false;    // mpv sharpen stage on
    int sharpenAmount = 0;   // 0..100, meaningful when sharpen is true
    std::string reason;      // "off" | "forced" | "low" | "scaled" | "sharp-only" | "hd" | "unknown"
};

// videoHeight is the file's height, screenHeight the display it is shown on.
// Both may be 0 when unknown, in which case nothing is changed.
// Automatic mode turns on sharpening only. The shader chain is the one stage
// that can cost frames on a weak GPU, and the whole point of automatic is that
// it never makes the video hitch, so it is opt-in through "always" alone.
PictureDecision decidePicture(int videoWidth, int videoHeight, int screenWidth, int screenHeight,
                              AutoUpscaleMode mode);

}  // namespace mss::media
