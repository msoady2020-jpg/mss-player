#include <string>

#include "mss/media/HwDecPolicy.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::media;

TEST(hwdec_mpv_values) {
    CHECK_EQ(HwDecPolicy::mpvValue(HwDecMode::AutoSafe), std::string("auto-safe"));
    CHECK_EQ(HwDecPolicy::mpvValue(HwDecMode::D3D11), std::string("d3d11va"));
    CHECK_EQ(HwDecPolicy::mpvValue(HwDecMode::DXVA2), std::string("dxva2"));
    CHECK_EQ(HwDecPolicy::mpvValue(HwDecMode::NvDec), std::string("nvdec"));
    CHECK_EQ(HwDecPolicy::mpvValue(HwDecMode::Off), std::string("no"));
}

TEST(hwdec_detects_active_backend) {
    CHECK(HwDecPolicy::isHardware("d3d11va"));
    CHECK(HwDecPolicy::isHardware("d3d11va-copy"));
    CHECK(HwDecPolicy::isHardware("nvdec"));
    CHECK(HwDecPolicy::isHardware("vaapi"));
    CHECK(!HwDecPolicy::isHardware("no"));
    CHECK(!HwDecPolicy::isHardware(""));
    CHECK(HwDecPolicy::isSoftware("no"));
    CHECK(HwDecPolicy::isSoftware("software"));
}

TEST(hwdec_keeps_working_when_hardware_is_active) {
    HwDecState state;
    state.requested = HwDecMode::D3D11;
    state.active = "d3d11va";
    state.hardwareAttempted = true;
    CHECK(HwDecPolicy::decide(state) == HwDecAction::Keep);
}

TEST(hwdec_retries_auto_safe_once_then_falls_back) {
    HwDecState state;
    state.requested = HwDecMode::D3D11;
    state.active = "no";
    state.hardwareAttempted = true;
    state.failures = 0;
    CHECK(HwDecPolicy::decide(state) == HwDecAction::RetryAutoSafe);

    state.requested = HwDecMode::AutoSafe;
    state.failures = 1;
    CHECK(HwDecPolicy::decide(state) == HwDecAction::FallbackToSoftware);
}

TEST(hwdec_respects_no_fallback_preference) {
    HwDecState state;
    state.requested = HwDecMode::AutoSafe;
    state.active = "no";
    state.hardwareAttempted = true;
    state.failures = 1;
    state.allowSoftwareFallback = false;
    CHECK(HwDecPolicy::decide(state) == HwDecAction::ReportFailure);
}

TEST(hwdec_off_is_never_changed) {
    HwDecState state;
    state.requested = HwDecMode::Off;
    state.active = "no";
    state.hardwareAttempted = false;
    CHECK(HwDecPolicy::decide(state) == HwDecAction::Keep);
}

TEST(hwdec_error_detection) {
    HwDecState state;
    state.requested = HwDecMode::AutoSafe;
    state.failures = 1;
    CHECK(HwDecPolicy::decideOnError(state, "Failed to initialize a hardware decoder") ==
          HwDecAction::FallbackToSoftware);
    CHECK(HwDecPolicy::decideOnError(state, "Could not open/initialize audio device") == HwDecAction::Keep);
    CHECK(HwDecPolicy::decideOnError(state, "D3D11 device creation failed") == HwDecAction::FallbackToSoftware);
}

TEST(hwdec_describe) {
    CHECK_EQ(HwDecPolicy::describe("d3d11va"), std::string("Direct3D 11"));
    CHECK_EQ(HwDecPolicy::describe("no"), std::string("software (CPU)"));
    CHECK_EQ(HwDecPolicy::describe(""), std::string("software (CPU)"));
}
