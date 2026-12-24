#include "mss/media/RenderGeometry.h"
#include "test_framework.h"

using namespace mss;

TEST(the_render_framebuffer_follows_the_widget_size) {
    // The reported bug: the picture kept the size of the widget's first paint, so
    // half the stage stayed black. Whatever the widget reports now is what mpv
    // must be asked to fill.
    const auto small = media::fboSizeFor(640, 360, 1.0);
    CHECK_EQ(small.width, 640);
    CHECK_EQ(small.height, 360);

    const auto resized = media::fboSizeFor(1920, 1080, 1.0);
    CHECK_EQ(resized.width, 1920);
    CHECK_EQ(resized.height, 1080);
    CHECK(resized.width > small.width);
    CHECK(resized.height > small.height);
}

TEST(the_render_framebuffer_scales_with_the_device_pixel_ratio) {
    const auto hidpi = media::fboSizeFor(800, 600, 1.5);
    CHECK_EQ(hidpi.width, 1200);
    CHECK_EQ(hidpi.height, 900);
}

TEST(a_collapsed_widget_still_asks_for_one_pixel) {
    // A widget that has not been laid out yet reports zero, and a zero-sized
    // framebuffer is an mpv error rather than a frame.
    const auto collapsed = media::fboSizeFor(0, 0, 2.0);
    CHECK_EQ(collapsed.width, 1);
    CHECK_EQ(collapsed.height, 1);
    const auto nonsense = media::fboSizeFor(100, 100, 0.0);
    CHECK_EQ(nonsense.width, 100);
    CHECK_EQ(nonsense.height, 100);
}
