#include "mss/media/RescueMode.h"

namespace mss::media {

std::vector<RescueProfile> rescueLadder() {
    return {RescueProfile::SoftwareDecode, RescueProfile::NoShaders, RescueProfile::Minimal};
}

std::string rescueProfileName(RescueProfile profile) {
    switch (profile) {
        case RescueProfile::Hardware: return "hardware";
        case RescueProfile::SoftwareDecode: return "software-decode";
        case RescueProfile::NoShaders: return "no-shaders";
        case RescueProfile::Minimal: return "minimal";
    }
    return "unknown";
}

RescueSettings rescueSettingsFor(RescueProfile profile) {
    RescueSettings settings;
    settings.label = rescueProfileName(profile);
    switch (profile) {
        case RescueProfile::Hardware:
            settings.hwdec = HwDecMode::AutoSafe;
            settings.shaders = true;
            settings.toneMapping = true;
            settings.pictureStages = true;
            break;
        case RescueProfile::SoftwareDecode:
            settings.hwdec = HwDecMode::Off;
            settings.shaders = true;
            settings.toneMapping = true;
            settings.pictureStages = true;
            break;
        case RescueProfile::NoShaders:
            settings.hwdec = HwDecMode::Off;
            settings.shaders = false;
            settings.toneMapping = false;
            settings.pictureStages = true;
            break;
        case RescueProfile::Minimal:
            settings.hwdec = HwDecMode::Off;
            settings.shaders = false;
            settings.toneMapping = false;
            settings.pictureStages = false;
            break;
    }
    return settings;
}

std::string rescueReport(const std::string& path, const std::string& firstError,
                         const std::vector<std::string>& attempts) {
    std::string report = "MSS Rescue Mode report\n";
    report += "file: " + path + "\n";
    report += "first error: " + (firstError.empty() ? "none reported" : firstError) + "\n";
    report += "attempts:\n";
    for (const auto& attempt : attempts) report += "  - " + attempt + "\n";
    report += "result: playback failed with every profile\n";
    report += "next: check the diagnostic log for the decoder messages above\n";
    return report;
}

}  // namespace mss::media
