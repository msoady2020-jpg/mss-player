#include "mss/platform/FileAssociations.h"

#include <algorithm>
#include <cctype>

namespace mss::platform {
namespace {

constexpr const char* kCapabilities = "Software\\mss.player\\Capabilities";
constexpr const char* kRegistered = "Software\\RegisteredApplications";
constexpr const char* kAppName = "MSS Player";

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

}  // namespace

std::vector<std::string> supportedExtensions() {
    return {".mp4", ".mkv", ".avi", ".mov", ".webm", ".mp3", ".flac", ".wav", ".m4a", ".srt"};
}

std::string progIdForExtension(const std::string& extension) {
    std::string ext = lower(extension);
    if (!ext.empty() && ext.front() != '.') ext.insert(ext.begin(), '.');
    static const std::vector<std::string> video{".mp4", ".mkv", ".avi", ".mov", ".webm"};
    static const std::vector<std::string> audio{".mp3", ".flac", ".wav", ".m4a"};
    if (std::find(video.begin(), video.end(), ext) != video.end()) return "mss.player.video";
    if (std::find(audio.begin(), audio.end(), ext) != audio.end()) return "mss.player.audio";
    if (ext == ".srt") return "mss.player.subtitle";
    return {};
}

AssociationPlan buildAssociationPlan(const std::string& exePath) {
    AssociationPlan plan;
    plan.capabilitiesKey = kCapabilities;
    plan.extensions = supportedExtensions();

    const std::string quotedExe = "\"" + exePath + "\"";
    const std::string icon = quotedExe + ",0";

    struct ProgId {
        const char* id;
        const char* label;
    };
    const ProgId progIds[] = {
        {"mss.player.video", "MSS Player video"},
        {"mss.player.audio", "MSS Player audio"},
        {"mss.player.subtitle", "MSS Player subtitle"},
    };

    for (const auto& progId : progIds) {
        const std::string base = std::string("Software\\Classes\\") + progId.id;
        plan.entries.push_back({base, "", progId.label});
        plan.entries.push_back({base + "\\DefaultIcon", "", icon});
        plan.entries.push_back({base + "\\shell\\open\\command", "", quotedExe + " \"%1\""});
        plan.entries.push_back({base + "\\shell", "", "open"});
    }

    // "Open with" for every extension: the ProgID is offered without becoming
    // the default, which Windows only lets the user choose.
    for (const auto& ext : plan.extensions) {
        const std::string progId = progIdForExtension(ext);
        if (progId.empty()) continue;
        plan.entries.push_back({std::string("Software\\Classes\\") + ext + "\\OpenWithProgids", progId, ""});
    }

    // Registered application with declared capabilities, the documented way an
    // app appears in Settings > Default apps.
    plan.entries.push_back({kCapabilities, "ApplicationName", kAppName});
    plan.entries.push_back({kCapabilities, "ApplicationDescription", "Offline media player"});
    plan.entries.push_back({kCapabilities, "ApplicationIcon", icon});
    for (const auto& ext : plan.extensions) {
        const std::string progId = progIdForExtension(ext);
        if (progId.empty()) continue;
        plan.entries.push_back({std::string(kCapabilities) + "\\FileAssociations", ext, progId});
    }
    plan.entries.push_back({kRegistered, kAppName, kCapabilities});
    return plan;
}

}  // namespace mss::platform
