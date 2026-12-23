#pragma once

#include <cstdint>
#include <string>

namespace mss::adaptive {

struct GpuInfo {
    std::string name;
    std::string vendor;
    int64_t memoryMb = 0;
    int tier = 0;                 // 0 unknown, 1 weak/integrated, 2 mid, 3 strong
    std::string backendHint;      // d3d11va | dxva2 | nvdec | vulkan | none
    bool hardwareDecode = false;
    bool hdrCapable = false;
};

struct DisplayInfo {
    int width = 0;
    int height = 0;
    double refreshHz = 0.0;
    int dpi = 96;
    std::string name;
};

struct HardwareProfile {
    std::string os;
    std::string cpuName;
    int physicalCores = 0;
    int logicalCores = 0;
    int64_t ramMb = 0;
    GpuInfo gpu;
    DisplayInfo display;
    bool laptop = false;
    int score = 0;               // composite 0..100
    std::string source;          // "live" or "fallback"
};

// Reads what the machine actually reports. Every platform-specific call has a
// portable fallback, so the app still starts on an unknown configuration.
class HardwareProbe {
public:
    static HardwareProfile probe();
    static int computeScore(const HardwareProfile& profile);

    // Pure helpers, unit-tested with real /proc and DXGI-shaped strings.
    static int classifyGpuTier(const std::string& name, int64_t memoryMb);
    static std::string gpuBackendFor(const std::string& vendor, bool windows);
    static int64_t parseMeminfoTotalMb(const std::string& meminfoText);
    static std::string parseCpuModelName(const std::string& cpuinfoText);
    static bool looksLikeLaptop(const std::string& machineInfo);

    static std::string toJson(const HardwareProfile& profile);
};

}  // namespace mss::adaptive
