#pragma once

#include <string>
#include <vector>

#include "mss/core/Types.h"

namespace mss::media {

// When mpv refuses a file, the player retries with progressively lighter
// settings instead of showing one error. The ladder is pure data so the retry
// order is unit-tested.
enum class RescueProfile { Hardware = 0, SoftwareDecode, NoShaders, Minimal };

struct RescueSettings {
    HwDecMode hwdec = HwDecMode::AutoSafe;
    bool shaders = false;
    bool toneMapping = false;
    bool pictureStages = false;
    std::string label;
};

std::vector<RescueProfile> rescueLadder();
RescueSettings rescueSettingsFor(RescueProfile profile);
std::string rescueProfileName(RescueProfile profile);

// The report written when every profile failed, so the user has the reason.
std::string rescueReport(const std::string& path, const std::string& firstError,
                         const std::vector<std::string>& attempts);

}  // namespace mss::media
