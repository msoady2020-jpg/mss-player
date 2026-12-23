#pragma once

#include <string>

namespace mss::media {

// Automatic picture enhancement: a low-resolution file is upscaled and
// sharpened without the user having to know what a shader is, a good file is
// left alone so it keeps the GPU to itself.
enum class AutoUpscaleMode { Auto = 0, Always, Off };

struct PictureDecision {
    bool upscale = false;    // Anime4K shaders on
    bool sharpen = false;    // mpv sharpen stage on
    int sharpenAmount = 0;   // 0..100, meaningful when sharpen is true
    std::string reason;      // "off" | "forced" | "low" | "scaled" | "sharp-only" | "hd" | "unknown"
};

// videoHeight is the file's height, screenHeight the display it is shown on.
// Both may be 0 when unknown, in which case nothing is changed.
// allowShaders is false when the app runs on the software rasterizer, where the
// shader path would cost more than it returns; an explicit "always" still wins.
PictureDecision decidePicture(int videoWidth, int videoHeight, int screenWidth, int screenHeight,
                              AutoUpscaleMode mode, bool allowShaders = true);

}  // namespace mss::media
