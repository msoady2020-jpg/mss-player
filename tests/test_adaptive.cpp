#include <string>

#include "mss/adaptive/AdaptiveEngine.h"
#include "mss/adaptive/HardwareProbe.h"
#include "mss/adaptive/PerfMonitor.h"
#include "test_framework.h"

using namespace mss::adaptive;

namespace {

HardwareProfile weakMachine() {
    HardwareProfile profile;
    profile.os = "Windows";
    profile.logicalCores = 2;
    profile.ramMb = 4096;
    profile.gpu.name = "Intel UHD Graphics 620";
    profile.gpu.vendor = "Intel";
    profile.gpu.tier = 1;
    profile.gpu.hardwareDecode = true;
    profile.gpu.backendHint = "d3d11va";
    return profile;
}

HardwareProfile strongMachine() {
    HardwareProfile profile;
    profile.os = "Windows";
    profile.logicalCores = 16;
    profile.ramMb = 32768;
    profile.gpu.name = "NVIDIA GeForce RTX 4070";
    profile.gpu.vendor = "NVIDIA";
    profile.gpu.tier = 3;
    profile.gpu.hardwareDecode = true;
    profile.gpu.backendHint = "d3d11va";
    profile.gpu.hdrCapable = true;
    return profile;
}

MediaLoad uhd() {
    MediaLoad media;
    media.width = 3840;
    media.height = 2160;
    media.fps = 23.976;
    media.bitDepth = 10;
    media.hdr = true;
    media.videoCodec = "hevc";
    return media;
}

MediaLoad sd() {
    MediaLoad media;
    media.width = 1280;
    media.height = 720;
    media.fps = 25.0;
    media.bitDepth = 8;
    media.videoCodec = "h264";
    return media;
}

}  // namespace

TEST(probe_parses_meminfo) {
    const std::string meminfo = "MemTotal:       16318420 kB\nMemFree: 1234 kB\n";
    CHECK_EQ(HardwareProbe::parseMeminfoTotalMb(meminfo), static_cast<int64_t>(15935));
    CHECK_EQ(HardwareProbe::parseMeminfoTotalMb("nonsense"), static_cast<int64_t>(0));
}

TEST(probe_parses_cpu_model) {
    const std::string cpuinfo = "processor\t: 0\nmodel name\t: Intel(R) Core(TM) i7-9750H CPU @ 2.60GHz\n";
    CHECK_EQ(HardwareProbe::parseCpuModelName(cpuinfo), std::string("Intel(R) Core(TM) i7-9750H CPU @ 2.60GHz"));
    CHECK_EQ(HardwareProbe::parseCpuModelName(""), std::string(""));
}

TEST(probe_classifies_gpus) {
    CHECK_EQ(HardwareProbe::classifyGpuTier("NVIDIA GeForce RTX 4070", 12288), 3);
    CHECK_EQ(HardwareProbe::classifyGpuTier("NVIDIA GeForce GTX 1650", 4096), 2);
    CHECK_EQ(HardwareProbe::classifyGpuTier("Intel(R) UHD Graphics 620", 128), 1);
    CHECK_EQ(HardwareProbe::classifyGpuTier("Microsoft Basic Render Driver", 0), 1);
    CHECK_EQ(HardwareProbe::classifyGpuTier("", 0), 0);
}

TEST(probe_backend_hint) {
    CHECK_EQ(HardwareProbe::gpuBackendFor("NVIDIA", true), std::string("d3d11va"));
    CHECK_EQ(HardwareProbe::gpuBackendFor("NVIDIA", false), std::string("nvdec"));
    CHECK_EQ(HardwareProbe::gpuBackendFor("Intel", false), std::string("vaapi"));
    CHECK_EQ(HardwareProbe::gpuBackendFor("Unknown", false), std::string("none"));
}

TEST(probe_live_machine_has_cores) {
    const HardwareProfile profile = HardwareProbe::probe();
    CHECK(profile.logicalCores >= 1);
    CHECK(!profile.os.empty());
    CHECK(profile.score > 0);
    CHECK(profile.gpu.tier >= 0);
}

TEST(adaptive_load_estimation) {
    CHECK(AdaptiveEngine::estimateLoad(uhd()) > AdaptiveEngine::estimateLoad(sd()));
    CHECK(AdaptiveEngine::needsHardwareDecode(uhd()));
    CHECK(!AdaptiveEngine::needsHardwareDecode(sd()));
}

TEST(adaptive_weak_machine_gets_performance_mode) {
    const Recommendation recommendation = AdaptiveEngine::recommend(weakMachine(), uhd());
    CHECK(recommendation.mode == mss::PerfMode::Performance);
    CHECK(!recommendation.heavyStagesAllowed);
    CHECK(!recommendation.reasons.empty());
    CHECK(recommendation.cacheMb >= 512);
}

TEST(adaptive_strong_machine_gets_quality_mode) {
    const Recommendation recommendation = AdaptiveEngine::recommend(strongMachine(), uhd());
    CHECK(recommendation.mode == mss::PerfMode::Quality);
    CHECK(recommendation.heavyStagesAllowed);
    CHECK(recommendation.hwdec == mss::HwDecMode::AutoSafe);
}

TEST(adaptive_low_ram_forces_low_mode) {
    HardwareProfile machine = strongMachine();
    machine.ramMb = 2048;
    const Recommendation recommendation = AdaptiveEngine::recommend(machine, sd());
    CHECK(recommendation.mode == mss::PerfMode::Low);
    CHECK(recommendation.cacheMb <= 256);
}

TEST(adaptive_never_promises_hardware_without_gpu) {
    HardwareProfile machine = weakMachine();
    machine.gpu.hardwareDecode = false;
    machine.gpu.tier = 0;
    const Recommendation recommendation = AdaptiveEngine::recommend(machine, sd());
    CHECK(recommendation.hwdec == mss::HwDecMode::AutoSafe);
    CHECK(recommendation.suggestSoftwareFallback);
}

TEST(perf_monitor_detects_drops) {
    PerfMonitor monitor;
    for (int i = 0; i < 10; ++i) monitor.addSample(24.0, 60, 400, 1.0);
    CHECK(monitor.shouldSuggestDowngrade());
    CHECK(monitor.dropRatio() > 0.08);

    monitor.reset();
    for (int i = 0; i < 20; ++i) monitor.addSample(23.976, 0, 480, 1.0);
    CHECK(!monitor.shouldSuggestDowngrade());
    CHECK_NEAR(monitor.averageFps(), 23.976, 0.01);
}

TEST(perf_monitor_needs_a_window) {
    PerfMonitor monitor;
    monitor.addSample(24.0, 100, 10, 1.0);
    CHECK(!monitor.shouldSuggestDowngrade());
}
