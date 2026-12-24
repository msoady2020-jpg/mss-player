#include "mss/platform/FileAssociations.h"

#include <algorithm>
#include <cctype>

#include "mss/core/Fs.h"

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
    // The real lists the player uses, so "Open with" covers every file the app
    // can actually play instead of a hand-kept shortlist.
    std::vector<std::string> out;
    for (const auto& ext : fs::videoExtensionList()) out.push_back("." + ext);
    for (const auto& ext : fs::audioExtensionList()) out.push_back("." + ext);
    for (const char* ext : {"srt", "vtt", "ass", "ssa", "sub", "sbv"}) out.push_back(std::string(".") + ext);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::string progIdForExtension(const std::string& extension) {
    std::string ext = lower(extension);
    if (!ext.empty() && ext.front() != '.') ext.insert(ext.begin(), '.');
    if (ext.empty() || ext.front() != '.') return {};
    const std::string bare = ext.substr(1);
    if (fs::isVideoExtension(bare)) return "mss.player.video";
    if (fs::isAudioExtension(bare)) return "mss.player.audio";
    if (fs::isSubtitleExtension(bare)) return "mss.player.subtitle";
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

    // Explorer's own list of programs: "Open with" and the chooser use this key,
    // and it works for an exe that lives in a folder rather than in Program
    // Files, which is exactly how this app ships.
    const std::string exeName = fs::fileName(exePath);
    plan.applicationsKey = std::string("Software\\Classes\\Applications\\") + exeName;
    plan.entries.push_back({plan.applicationsKey, "FriendlyAppName", kAppName});
    plan.entries.push_back({plan.applicationsKey + "\\DefaultIcon", "", icon});
    plan.entries.push_back({plan.applicationsKey + "\\shell\\open\\command", "", quotedExe + " \"%1\""});
    for (const auto& ext : plan.extensions) {
        plan.entries.push_back({plan.applicationsKey + "\\SupportedTypes", ext, ""});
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
