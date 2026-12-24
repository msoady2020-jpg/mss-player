#include <string>

#include "mss/media/AudioChain.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::media;

TEST(audio_chain_is_empty_when_nothing_is_enabled) {
    AudioChainInput input;
    CHECK(buildAudioFilterChain(input).empty());
}

TEST(audio_chain_keeps_the_signal_clean_below_full_scale) {
    AudioChainInput input;
    input.volume = 1.0;
    const std::string chain = buildAudioFilterChain(input);
    CHECK(chain.find("alimiter") == std::string::npos);
}

TEST(audio_chain_adds_a_limiter_above_full_scale) {
    AudioChainInput input;
    input.volume = 1.4;
    const std::string chain = buildAudioFilterChain(input);
    CHECK(chain.find("alimiter") != std::string::npos);
}

TEST(audio_chain_boost_quiet_uses_dynamic_normalization) {
    AudioChainInput input;
    input.boostQuiet = true;
    const std::string chain = buildAudioFilterChain(input);
    CHECK(chain.find("dynaudnorm") != std::string::npos);
    CHECK(chain.find("alimiter") != std::string::npos);
}

TEST(audio_chain_night_mode_lifts_dialogue_and_cuts_low_end) {
    AudioChainInput input;
    input.nightMode = true;
    const std::string chain = buildAudioFilterChain(input);
    CHECK(chain.find("f=2500") != std::string::npos);
    CHECK(chain.find("f=80") != std::string::npos);
    CHECK(chain.find("alimiter") != std::string::npos);
    // Night mode owns the chain: no duplicate normalization stages.
    CHECK(chain.find("dynaudnorm") != std::string::npos);
    CHECK(chain.find(",dynaudnorm") == std::string::npos);
}

TEST(audio_chain_includes_equalizer_bands) {
    AudioChainInput input;
    input.eq[3] = 6.0;
    input.bassDb = 3.0;
    const std::string chain = buildAudioFilterChain(input);
    CHECK(chain.find("equalizer=f=250") != std::string::npos);
    CHECK(chain.find("bass=g=3.0") != std::string::npos);
}

TEST(volume_helpers_clamp_and_flag_clipping) {
    CHECK_EQ(volumePercent(1.0), 100);
    CHECK_EQ(volumePercent(1.5), 150);
    CHECK_EQ(volumePercent(3.0), 150);
    CHECK_EQ(volumePercent(-1.0), 0);
    CHECK(clippingRisk(1.2));
    CHECK(!clippingRisk(1.0));
}
