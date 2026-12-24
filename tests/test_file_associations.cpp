#include <algorithm>
#include <string>

#include "mss/core/Fs.h"
#include "mss/platform/FileAssociations.h"
#include "test_framework.h"

using namespace mss::platform;

namespace {
bool hasEntry(const AssociationPlan& plan, const std::string& key, const std::string& name,
              const std::string& value) {
    return std::any_of(plan.entries.begin(), plan.entries.end(), [&](const AssociationEntry& entry) {
        return entry.key == key && entry.name == name && entry.value == value;
    });
}
}  // namespace

TEST(file_associations_cover_the_requested_extensions) {
    const auto extensions = supportedExtensions();
    // Every format the player opens, not a hand-kept shortlist: a file the app
    // can play must also be offerable in "Open with".
    CHECK(static_cast<int>(extensions.size()) > 40);
    for (const char* expected : {".mp4", ".mkv", ".avi", ".mov", ".webm", ".wmv", ".ts", ".m2ts", ".3gp",
                                 ".mp3", ".flac", ".wav", ".m4a", ".opus", ".ape", ".srt", ".ass", ".vtt"}) {
        CHECK(std::find(extensions.begin(), extensions.end(), std::string(expected)) != extensions.end());
    }
    // Nothing the player cannot open sneaks in.
    for (const auto& ext : extensions) {
        const std::string bare = ext.front() == '.' ? ext.substr(1) : ext;
        CHECK(mss::fs::isVideoExtension(bare) || mss::fs::isAudioExtension(bare) || mss::fs::isSubtitleExtension(bare));
    }
}

TEST(file_associations_map_extensions_to_progids) {
    CHECK_EQ(progIdForExtension(".mp4"), std::string("mss.player.video"));
    CHECK_EQ(progIdForExtension("mkv"), std::string("mss.player.video"));
    CHECK_EQ(progIdForExtension(".MP3"), std::string("mss.player.audio"));
    CHECK_EQ(progIdForExtension(".srt"), std::string("mss.player.subtitle"));
    CHECK(progIdForExtension(".xyz").empty());
}

TEST(file_associations_plan_registers_capabilities_and_open_with) {
    const auto plan = buildAssociationPlan("C:\\Apps\\MSS\\mss-player.exe");
    CHECK_EQ(plan.capabilitiesKey, std::string("Software\\mss.player\\Capabilities"));
    CHECK(hasEntry(plan, "Software\\Classes\\mss.player.video\\shell\\open\\command", "",
                   "\"C:\\Apps\\MSS\\mss-player.exe\" \"%1\""));
    CHECK(hasEntry(plan, "Software\\Classes\\.mp4\\OpenWithProgids", "mss.player.video", ""));
    CHECK(hasEntry(plan, "Software\\Classes\\.srt\\OpenWithProgids", "mss.player.subtitle", ""));
    CHECK(hasEntry(plan, "Software\\mss.player\\Capabilities\\FileAssociations", ".mkv", "mss.player.video"));
    CHECK(hasEntry(plan, "Software\\RegisteredApplications", "MSS Player", "Software\\mss.player\\Capabilities"));
    CHECK(hasEntry(plan, "Software\\mss.player\\Capabilities", "ApplicationName", "MSS Player"));
}
