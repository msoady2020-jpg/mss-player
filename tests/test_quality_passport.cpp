#include <string>

#include "mss/media/QualityPassport.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::media;

namespace {
MediaInfo makeInfo(int width, int height, const std::string& codec, bool hdr) {
    MediaInfo info;
    info.width = width;
    info.height = height;
    info.videoCodec = codec;
    info.audioCodec = "aac";
    info.hasVideo = true;
    info.hasAudio = true;
    info.fps = 23.976;
    info.bitrate = 8000000;
    info.sizeBytes = 3LL * 1024 * 1024 * 1024;
    info.hdr10 = hdr;
    info.bitDepth = hdr ? 10 : 8;
    info.pixelFormat = hdr ? "yuv420p10le" : "yuv420p";
    TrackInfo audio;
    audio.type = TrackType::Audio;
    info.tracks.push_back(audio);
    TrackInfo subs;
    subs.type = TrackType::Subtitle;
    info.tracks.push_back(subs);
    return info;
}
}  // namespace

TEST(passport_classifies_resolution) {
    PassportContext context;
    const auto fourK = buildPassport(makeInfo(3840, 2160, "hevc", true), context);
    CHECK_EQ(fourK.resolutionClass, std::string("4K"));
    CHECK(fourK.hdr);
    CHECK_EQ(fourK.audioTracks, 1);
    CHECK_EQ(fourK.subtitleTracks, 1);
    const auto sd = buildPassport(makeInfo(640, 360, "h264", false), context);
    CHECK_EQ(sd.resolutionClass, std::string("SD"));
    CHECK(!sd.hdr);
}

TEST(passport_flags_hdr_work_on_software_rendering) {
    PassportContext hardware;
    hardware.hardwareDecode = true;
    PassportContext software;
    software.hardwareDecode = false;
    software.softwareRendering = true;
    const auto hw = buildPassport(makeInfo(3840, 2160, "hevc", true), hardware);
    const auto sw = buildPassport(makeInfo(3840, 2160, "hevc", true), software);
    CHECK(hw.compatibility > sw.compatibility);
    CHECK(sw.compatibility < 85);
}

TEST(passport_suggests_upscaling_for_low_resolution) {
    PassportContext context;
    const auto passport = buildPassport(makeInfo(720, 480, "mpeg4", false), context);
    bool mentionsUpscale = false;
    for (const auto& line : passport.suggestions) {
        if (line.find("upscal") != std::string::npos) mentionsUpscale = true;
    }
    CHECK(mentionsUpscale);
}

TEST(passport_penalises_unknown_codecs) {
    PassportContext context;
    const auto known = buildPassport(makeInfo(1920, 1080, "h264", false), context);
    const auto unknown = buildPassport(makeInfo(1920, 1080, "xyzvideo", false), context);
    CHECK(known.compatibility > unknown.compatibility);
    CHECK_EQ(known.verdict, std::string("plays natively"));
}

TEST(passport_text_has_both_sections) {
    PassportContext context;
    const auto passport = buildPassport(makeInfo(1920, 1080, "h264", false), context);
    const std::string text = passport.toText();
    CHECK(text.find("MSS Quality Passport") != std::string::npos);
    CHECK(text.find("Facts") != std::string::npos);
    CHECK(text.find("Suggested settings") != std::string::npos);
    CHECK(text.find("1920x1080") != std::string::npos);
}
