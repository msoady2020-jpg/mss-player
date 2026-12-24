#pragma once

#include <string>

#include "mss/core/Types.h"

namespace mss::media {

// The audio filter chain is built as a pure value so it can be unit-tested
// without libmpv: the engine only forwards the resulting string to mpv's `af`.
struct AudioChainInput {
    std::array<double, 10> eq{0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    double bassDb = 0.0;
    double trebleDb = 0.0;
    bool dialogueBoost = false;
    bool normalize = false;
    bool boostQuiet = false;
    bool nightMode = false;
    double volume = 1.0;   // 1.0 = 100%
    bool limiter = true;   // safety limiter whenever the signal can exceed full scale
};

// mpv `af` value: comma-separated libavfilter chain, empty when nothing applies.
std::string buildAudioFilterChain(const AudioChainInput& input);

// Loudness lift for quiet files: dynamic normalization that only raises what is
// below the target and leaves already-loud material alone.
inline constexpr double kVolumeCeiling = 1.5;  // 150%

// 0..1.5, and 100% is the natural maximum, so anything above it can clip.
double clampVolume(double volume);
int volumePercent(double volume);
bool clippingRisk(double volume);

}  // namespace mss::media
