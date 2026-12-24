#include <algorithm>
#include <string>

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
    CHECK_EQ(static_cast<int>(extensions.size()), 10);
    for (const char* expected : {".mp4", ".mkv", ".avi", ".mov", ".webm", ".mp3", ".flac", ".wav", ".m4a", ".srt"}) {
        CHECK(std::find(extensions.begin(), extensions.end(), std::string(expected)) != extensions.end());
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
