#include <string>

#include "mss/media/FrameFit.h"
#include "test_framework.h"

using namespace mss::media;

TEST(frame_fit_parses_cropdetect_output) {
    const auto crop = parseCropdetect("[Parsed_cropdetect_2 @ 0x1] x1:0 x2:1919 y1:139 y2:939 w:1920 h:800 x:0 y:140 crop=1920:800:0:140");
    CHECK(crop.valid());
    CHECK_EQ(crop.width, 1920);
    CHECK_EQ(crop.height, 800);
    CHECK_EQ(crop.y, 140);
}

TEST(frame_fit_rejects_lines_without_a_crop) {
    CHECK(!parseCropdetect("frame= 100 fps=0.0").valid());
    CHECK(!parseCropdetect("crop=0:0:0:0").valid());
}

TEST(frame_fit_measures_the_bars) {
    const auto crop = parseCropdetect("crop=1920:800:0:140");
    const double fraction = verticalBarFraction(crop, 1080);
    CHECK(fraction > 0.25 && fraction < 0.27);
    CHECK(barsWorthCropping(crop, 1080));
    const auto full = parseCropdetect("crop=1920:1080:0:0");
    CHECK(!barsWorthCropping(full, 1080));
}

TEST(frame_fit_keeps_subtitles_inside_the_picture) {
    CHECK_EQ(clampSubtitleTop(1000, 60, 140, 940), 880);
    CHECK_EQ(clampSubtitleTop(100, 60, 140, 940), 140);
    CHECK_EQ(clampSubtitleTop(500, 60, 140, 940), 500);
    CHECK_EQ(clampSubtitleTop(500, 2000, 140, 940), 140);
}
