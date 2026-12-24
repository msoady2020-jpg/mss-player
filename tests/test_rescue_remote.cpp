#include <string>

#include "mss/media/RescueMode.h"
#include "mss/net/RemoteControl.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::media;
using namespace mss::net;

TEST(rescue_ladder_gets_lighter_each_step) {
    const auto ladder = rescueLadder();
    CHECK_EQ(static_cast<int>(ladder.size()), 3);
    const auto software = rescueSettingsFor(ladder[0]);
    const auto minimal = rescueSettingsFor(ladder[2]);
    CHECK(software.hwdec == HwDecMode::Off);
    CHECK(software.shaders);
    CHECK(!minimal.shaders);
    CHECK(!minimal.pictureStages);
    CHECK_EQ(minimal.label, std::string("minimal"));
}

TEST(rescue_report_names_the_attempts) {
    const std::string report = rescueReport("C:/a.mkv", "Could not open", {"software-decode", "minimal"});
    CHECK(report.find("C:/a.mkv") != std::string::npos);
    CHECK(report.find("Could not open") != std::string::npos);
    CHECK(report.find("software-decode") != std::string::npos);
    CHECK(report.find("failed") != std::string::npos);
}

TEST(remote_parses_the_request_line) {
    const auto request = parseRemoteRequest("GET /cmd?pin=1234&do=seek&value=42.5 HTTP/1.1");
    CHECK_EQ(request.method, std::string("GET"));
    CHECK_EQ(request.path, std::string("/cmd"));
    CHECK_EQ(request.query.at("do"), std::string("seek"));
    CHECK_EQ(request.query.at("value"), std::string("42.5"));
}

TEST(remote_requires_the_pin) {
    const auto request = parseRemoteRequest("GET /cmd?pin=0000&do=pause HTTP/1.1");
    const auto rejected = routeRemoteCommand(request, "1234");
    CHECK(rejected.kind == RemoteCommandKind::None);
    CHECK_EQ(rejected.reason, std::string("wrong pin"));
    const auto accepted = routeRemoteCommand(request, "0000");
    CHECK(accepted.kind == RemoteCommandKind::Pause);
}

TEST(remote_routes_the_commands) {
    const auto seek = routeRemoteCommand(parseRemoteRequest("GET /cmd?pin=1&do=seek&value=90 HTTP/1.1"), "1");
    CHECK(seek.kind == RemoteCommandKind::Seek);
    CHECK(seek.value > 89.0);
    const auto volume = routeRemoteCommand(parseRemoteRequest("GET /cmd?pin=1&do=volume&value=1.3 HTTP/1.1"), "1");
    CHECK(volume.kind == RemoteCommandKind::Volume);
    CHECK(volume.value > 1.2);
    const auto page = routeRemoteCommand(parseRemoteRequest("GET / HTTP/1.1"), "1");
    CHECK(page.kind == RemoteCommandKind::Page);
    const auto bad = routeRemoteCommand(parseRemoteRequest("GET /cmd?pin=1&do=nope HTTP/1.1"), "1");
    CHECK(bad.kind == RemoteCommandKind::None);
}
