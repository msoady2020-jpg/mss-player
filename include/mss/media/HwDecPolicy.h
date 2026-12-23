#pragma once

#include <string>

#include "mss/core/Types.h"

namespace mss::media {

enum class HwDecAction {
    Keep,                // current state is fine
    RetryAutoSafe,       // the explicit backend failed once, let mpv pick
    FallbackToSoftware,  // give up on hardware and keep playing
    ReportFailure        // hardware failed and the user disabled fallback
};

struct HwDecState {
    HwDecMode requested = HwDecMode::AutoSafe;
    std::string active;          // mpv "hwdec-current"
    bool hardwareAttempted = false;
    int failures = 0;
    bool allowSoftwareFallback = true;
};

// Hardware decoding decisions, isolated from libmpv so they can be tested:
// auto-safe first, one retry on an explicit backend, then a clean software
// fallback instead of a frozen or crashed player.
class HwDecPolicy {
public:
    static std::string mpvValue(HwDecMode mode);
    static bool isSoftware(const std::string& active);
    static bool isHardware(const std::string& active);
    static HwDecAction decide(const HwDecState& state);
    static HwDecAction decideOnError(const HwDecState& state, const std::string& errorText);
    static std::string describe(const std::string& active);
};

}  // namespace mss::media
