#pragma once

#include <string>

namespace mss::media {

// Automatic picture enhancement: a low-resolution file is sharpened without the
// user having to know what a filter is, a good file is left alone so it keeps the
// GPU to itself. Automatic means automatic and cheap: the sharpen filter and the
// scaler, never the Anime4K shader chain. A user who wants the shaders asks for
// them - "always" - and that is the only mode that turns them on.
enum class AutoUpscaleMode { Auto = 0, Always, Off };

// What the machine can afford, decided once when the app starts from what the
// hardware probe already reports. The point is that the enhancement is strong
// enough to be obvious on a soft source and still inside the frame budget, so
// it never has to give way while the video plays: no tiers the user has to
// think about, no downgrade mid-playback.
struct MachineBudget {
    int sharpenCeiling = 45;   // how hard the sharpen may push, 0..100
    bool extraStages = false;  // deband and denoise on top, on a machine that can carry them
};

// gpuTier follows the hardware probe: 0 unknown, 1 weak or integrated, 2 mid,
// 3 strong. The weakest machine still gets a sharpen, because a sharpen is the
// cheapest visible improvement there is; it just gets a gentler one and none of
// the extra stages.
MachineBudget budgetFor(int gpuTier, int logicalCores, long long ramMb);

struct PictureDecision {
    bool upscale = false;    // Anime4K shaders on: only ever in "always" mode
    bool sharpen = false;    // mpv sharpen stage on
    int sharpenAmount = 0;   // 0..100, meaningful when sharpen is true
    bool deband = false;     // gradfun, only when the machine budget allows it
    int debandAmount = 0;    // 0..100
    bool denoise = false;    // hqdn3d, only when the machine budget allows it
    int denoiseAmount = 0;   // 0..100
    std::string reason;      // "off" | "forced" | "low" | "scaled" | "sharp-only" | "hd" | "unknown"
};

// videoHeight is the file's height, screenHeight the display it is shown on.
// Both may be 0 when unknown, in which case nothing is changed.
// Automatic mode turns on sharpening only. The shader chain is the one stage
// that can cost frames on a weak GPU, and the whole point of automatic is that
// it never makes the video hitch, so it is opt-in through "always" alone.
PictureDecision decidePicture(int videoWidth, int videoHeight, int screenWidth, int screenHeight,
                              AutoUpscaleMode mode, MachineBudget budget = {});

}  // namespace mss::media
