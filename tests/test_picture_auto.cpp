#include <string>

#include "mss/media/PictureAuto.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::media;

TEST(picture_auto_leaves_high_definition_alone) {
    const auto decision = decidePicture(1920, 1080, 1920, 1080, AutoUpscaleMode::Auto);
    CHECK(!decision.upscale);
    CHECK(!decision.sharpen);
    CHECK_EQ(decision.reason, std::string("hd"));
}

TEST(picture_auto_sharpens_low_definition_without_the_shader_chain) {
    // Automatic has to be the cheap subset: sharpening and the scaler, never the
    // Anime4K chain, which is the one stage that can cost frames on a weak GPU.
    const auto decision = decidePicture(640, 360, 1920, 1080, AutoUpscaleMode::Auto);
    CHECK(!decision.upscale);
    CHECK(decision.sharpen);
    CHECK_EQ(decision.reason, std::string("low"));
    CHECK(decision.sharpenAmount >= 35);
}

TEST(picture_auto_sharpens_a_file_under_half_the_screen) {
    const auto decision = decidePicture(1280, 720, 3840, 2160, AutoUpscaleMode::Auto);
    CHECK(!decision.upscale);
    CHECK(decision.sharpen);
    CHECK_EQ(decision.reason, std::string("scaled"));
}

TEST(picture_auto_only_sharpens_between_720_and_1080) {
    const auto decision = decidePicture(1280, 720, 1920, 1080, AutoUpscaleMode::Auto);
    CHECK(!decision.upscale);
    CHECK(decision.sharpen);
    CHECK_EQ(decision.reason, std::string("sharp-only"));
}

TEST(picture_auto_respects_the_off_and_always_modes) {
    const auto off = decidePicture(640, 360, 1920, 1080, AutoUpscaleMode::Off);
    CHECK(!off.upscale);
    CHECK(!off.sharpen);
    CHECK_EQ(off.reason, std::string("off"));

    const auto always = decidePicture(1920, 1080, 1920, 1080, AutoUpscaleMode::Always);
    CHECK(always.upscale);
    CHECK_EQ(always.reason, std::string("forced"));
}

TEST(picture_auto_only_the_explicit_always_mode_uses_shaders) {
    // Every automatic path stays on the cheap chain; the shader chain exists only
    // where the user asked for it by name.
    CHECK(!decidePicture(640, 360, 1920, 1080, AutoUpscaleMode::Auto).upscale);
    CHECK(!decidePicture(320, 180, 1920, 1080, AutoUpscaleMode::Auto).upscale);
    CHECK(!decidePicture(1280, 720, 3840, 2160, AutoUpscaleMode::Auto).upscale);
    CHECK(decidePicture(640, 360, 1920, 1080, AutoUpscaleMode::Always).upscale);
}

TEST(picture_auto_handles_unknown_sizes) {
    const auto decision = decidePicture(0, 0, 0, 0, AutoUpscaleMode::Auto);
    CHECK(!decision.upscale);
    CHECK_EQ(decision.reason, std::string("unknown"));
}
