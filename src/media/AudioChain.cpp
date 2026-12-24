#include "mss/media/AudioChain.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mss::media {
namespace {

void append(std::string& chain, const std::string& filter) {
    if (!chain.empty()) chain.push_back(',');
    chain += filter;
}

}  // namespace

double clampVolume(double volume) {
    if (!std::isfinite(volume)) return 1.0;
    return std::clamp(volume, 0.0, kVolumeCeiling);
}

int volumePercent(double volume) {
    return static_cast<int>(std::lround(clampVolume(volume) * 100.0));
}

bool clippingRisk(double volume) { return clampVolume(volume) > 1.0001; }

std::string buildAudioFilterChain(const AudioChainInput& input) {
    std::string chain;
    static const double kFrequencies[10] = {31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
    for (size_t i = 0; i < 10; ++i) {
        if (std::fabs(input.eq[i]) < 0.05) continue;
        char band[96];
        std::snprintf(band, sizeof band, "equalizer=f=%.0f:width_type=o:width=1:g=%.1f", kFrequencies[i], input.eq[i]);
        append(chain, band);
    }
    if (std::fabs(input.bassDb) > 0.05) {
        char band[64];
        std::snprintf(band, sizeof band, "bass=g=%.1f", input.bassDb);
        append(chain, band);
    }
    if (std::fabs(input.trebleDb) > 0.05) {
        char band[64];
        std::snprintf(band, sizeof band, "treble=g=%.1f", input.trebleDb);
        append(chain, band);
    }

    // Night mode: lift dialogue, pull the low end down, tame the peaks. It is a
    // single switch so the user does not have to build the chain himself.
    if (input.nightMode) {
        append(chain, "dynaudnorm=f=250:g=15:p=0.9:m=8");
        append(chain, "equalizer=f=2500:width_type=o:width=1:g=4");
        append(chain, "equalizer=f=80:width_type=o:width=1:g=-5");
        append(chain, "alimiter=level_in=1:level_out=1:limit=0.95:attack=5:release=50");
        return chain;
    }

    if (input.dialogueBoost) append(chain, "equalizer=f=2500:width_type=o:width=1:g=3");
    if (input.boostQuiet) append(chain, "dynaudnorm=f=250:g=15:p=0.9:m=12");
    if (input.normalize && !input.boostQuiet) append(chain, "dynaudnorm=f=250:g=15");

    // Above 100% the gain can push samples past full scale; the limiter keeps
    // that from turning into hard clipping. Below 100% nothing is added so the
    // untouched signal stays untouched.
    const bool needsLimiter = input.limiter && (clippingRisk(input.volume) || input.boostQuiet);
    if (needsLimiter) append(chain, "alimiter=level_in=1:level_out=1:limit=0.95:attack=5:release=50");

    return chain;
}

}  // namespace mss::media
