#pragma once

#include <string>
#include <vector>

#include "mss/adaptive/HardwareProbe.h"
#include "mss/core/Types.h"

namespace mss::adaptive {

struct MediaLoad {
    int width = 0;
    int height = 0;
    double fps = 0.0;
    int bitDepth = 8;
    bool hdr = false;
    std::string videoCodec;
};

struct Recommendation {
    PerfMode mode = PerfMode::Balanced;
    HwDecMode hwdec = HwDecMode::AutoSafe;
    bool heavyStagesAllowed = true;
    int cacheMb = 512;
    int estimatedLoad = 0;         // 0..100
    bool suggestSoftwareFallback = false;
    std::vector<std::string> reasons;
};

// MSS Adaptive Engine: turns a hardware profile plus the media being opened into
// a concrete starting configuration. Pure function, no side effects, so it can be
// tested and previewed in the UI before anything is applied.
class AdaptiveEngine {
public:
    static Recommendation recommend(const HardwareProfile& hardware, const MediaLoad& media);
    static int estimateLoad(const MediaLoad& media);
    static bool needsHardwareDecode(const MediaLoad& media);
    static std::string describe(const Recommendation& recommendation);
    static std::string toJson(const Recommendation& recommendation);
};

}  // namespace mss::adaptive
