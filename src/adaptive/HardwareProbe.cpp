#include "mss/adaptive/HardwareProbe.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <thread>
#include <vector>

#include "mss/core/Fs.h"
#include "mss/core/Json.h"
#include "mss/core/Log.h"
#include "mss/core/Str.h"

#if defined(_WIN32)
#include <windows.h>
#if __has_include(<dxgi.h>)
#include <dxgi.h>
#define MSS_HAVE_DXGI 1
#endif
#endif

namespace mss::adaptive {
namespace {

std::string lower(std::string_view text) { return str::toLower(text); }

bool hasAny(const std::string& haystack, std::initializer_list<const char*> needles) {
    for (const char* needle : needles) {
        if (haystack.find(needle) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

int HardwareProbe::classifyGpuTier(const std::string& name, int64_t memoryMb) {
    const std::string gpu = lower(name);
    if (gpu.empty()) return 0;

    // Strong discrete parts.
    if (hasAny(gpu, {"rtx 50", "rtx 40", "rtx 3090", "rtx 3080", "rtx 3070", "rx 7900", "rx 7800", "rx 6900",
                     "rx 6800", "arc a7", "quadro rtx", "rtx a"})) {
        return 3;
    }
    // Mid-range discrete and modern integrated.
    if (hasAny(gpu, {"rtx 30", "rtx 20", "gtx 16", "gtx 1080", "gtx 1070", "rx 6700", "rx 6600", "rx 5700",
                     "rx 5600", "rx 580", "rx 5500", "arc a5", "iris xe", "radeon 780m", "radeon 680m",
                     "vega 8", "vega 11", "apple m1", "apple m2", "apple m3"})) {
        return 2;
    }
    // Weak integrated / very old discrete.
    if (hasAny(gpu, {"intel", "uhd", "hd graphics", "radeon r5", "radeon r7", "gt 1030", "gt 730", "gt 710",
                     "microsoft basic", "llvmpipe", "swiftshader", "vmware", "virtualbox"})) {
        return 1;
    }
    if (memoryMb >= 4096) return 2;
    if (memoryMb > 0 && memoryMb < 1024) return 1;
    return 1;
}

std::string HardwareProbe::gpuBackendFor(const std::string& vendor, bool windows) {
    const std::string v = lower(vendor);
    if (windows) {
        if (v.find("nvidia") != std::string::npos) return "d3d11va";
        if (v.find("intel") != std::string::npos) return "d3d11va";
        if (v.find("amd") != std::string::npos || v.find("ati") != std::string::npos) return "d3d11va";
        return "d3d11va";
    }
    if (v.find("nvidia") != std::string::npos) return "nvdec";
    if (v.find("intel") != std::string::npos) return "vaapi";
    if (v.find("amd") != std::string::npos) return "vaapi";
    return "none";
}

int64_t HardwareProbe::parseMeminfoTotalMb(const std::string& meminfoText) {
    std::istringstream stream(meminfoText);
    std::string line;
    while (std::getline(stream, line)) {
        if (!str::startsWith(line, "MemTotal:")) continue;
        const std::string rest = line.substr(9);
        int64_t kb = 0;
        std::istringstream numbers(rest);
        numbers >> kb;
        if (kb > 0) return kb / 1024;
    }
    return 0;
}

std::string HardwareProbe::parseCpuModelName(const std::string& cpuinfoText) {
    std::istringstream stream(cpuinfoText);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.find("model name") == std::string::npos) continue;
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        return str::trim(line.substr(colon + 1));
    }
    return {};
}

bool HardwareProbe::looksLikeLaptop(const std::string& machineInfo) {
    const std::string info = lower(machineInfo);
    return info.find("laptop") != std::string::npos || info.find("notebook") != std::string::npos ||
           info.find("portable") != std::string::npos;
}

int HardwareProbe::computeScore(const HardwareProfile& profile) {
    int score = 20;
    if (profile.logicalCores >= 4) score += 10;
    if (profile.logicalCores >= 8) score += 10;
    if (profile.logicalCores >= 16) score += 5;
    if (profile.ramMb >= 4096) score += 10;
    if (profile.ramMb >= 8192) score += 10;
    if (profile.ramMb >= 16384) score += 5;
    score += profile.gpu.tier * 10;
    if (profile.gpu.hardwareDecode) score += 5;
    return std::min(100, std::max(0, score));
}

HardwareProfile HardwareProbe::probe() {
    HardwareProfile profile;
    profile.source = "live";
    profile.logicalCores = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    profile.physicalCores = std::max(1, profile.logicalCores / 2);

#if defined(_WIN32)
    profile.os = "Windows";
    {
        SYSTEM_INFO info{};
        GetNativeSystemInfo(&info);
        profile.logicalCores = static_cast<int>(std::max<DWORD>(1, info.dwNumberOfProcessors));
        profile.physicalCores = std::max(1, profile.logicalCores / 2);
        if (info.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64) profile.os += " x64";
    }
    {
        MEMORYSTATUSEX memory{};
        memory.dwLength = sizeof(memory);
        if (GlobalMemoryStatusEx(&memory)) profile.ramMb = static_cast<int64_t>(memory.ullTotalPhys / (1024 * 1024));
    }
    {
        char name[512] = {};
        DWORD size = sizeof(name);
        if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                         "ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &size) == ERROR_SUCCESS) {
            profile.cpuName = str::trim(name);
        }
    }
#if defined(MSS_HAVE_DXGI)
    {
        IDXGIFactory* factory = nullptr;
        if (SUCCEEDED(CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void**>(&factory))) && factory) {
            IDXGIAdapter* adapter = nullptr;
            int64_t bestMemory = 0;
            std::string bestName;
            std::string bestVendor;
            for (UINT i = 0; factory->EnumAdapters(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
                DXGI_ADAPTER_DESC desc{};
                if (SUCCEEDED(adapter->GetDesc(&desc))) {
                    const std::string name = str::trim(std::string(desc.Description, desc.Description + 128));
                    const int64_t memory = static_cast<int64_t>(desc.DedicatedVideoMemory / (1024 * 1024));
                    if (memory >= bestMemory && name.find("Microsoft Basic") == std::string::npos) {
                        bestMemory = memory;
                        bestName = name;
                        const uint32_t vendorId = desc.VendorId;
                        bestVendor = vendorId == 0x10DE ? "NVIDIA" : vendorId == 0x8086 ? "Intel"
                                     : (vendorId == 0x1002 || vendorId == 0x1022) ? "AMD"
                                                                                    : "Unknown";
                    }
                }
                adapter->Release();
            }
            factory->Release();
            profile.gpu.name = bestName;
            profile.gpu.vendor = bestVendor;
            profile.gpu.memoryMb = bestMemory;
        }
    }
#endif
    {
        DEVMODEA mode{};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode)) {
            profile.display.width = static_cast<int>(mode.dmPelsWidth);
            profile.display.height = static_cast<int>(mode.dmPelsHeight);
            profile.display.refreshHz = static_cast<double>(mode.dmDisplayFrequency);
        }
        HDC dc = GetDC(nullptr);
        if (dc) {
            profile.display.dpi = GetDeviceCaps(dc, LOGPIXELSX);
            ReleaseDC(nullptr, dc);
        }
    }
#elif defined(__linux__)
    profile.os = "Linux";
    const std::string cpuinfo = fs::readFileOr("/proc/cpuinfo");
    profile.cpuName = parseCpuModelName(cpuinfo);
    profile.ramMb = parseMeminfoTotalMb(fs::readFileOr("/proc/meminfo"));
    if (profile.logicalCores <= 1) {
        int count = 0;
        std::istringstream stream(cpuinfo);
        std::string line;
        while (std::getline(stream, line)) {
            if (str::startsWith(line, "processor")) ++count;
        }
        if (count > 0) profile.logicalCores = count;
    }
    {
        const std::string vendorFile = fs::readFileOr("/sys/class/drm/card0/device/vendor");
        const std::string vendor = lower(vendorFile);
        if (vendor.find("0x10de") != std::string::npos) profile.gpu.vendor = "NVIDIA";
        else if (vendor.find("0x8086") != std::string::npos) profile.gpu.vendor = "Intel";
        else if (vendor.find("0x1002") != std::string::npos) profile.gpu.vendor = "AMD";
        profile.gpu.name = profile.gpu.vendor.empty() ? "Unknown GPU" : profile.gpu.vendor + " GPU";
    }
#else
    profile.os = "Unknown";
#endif

    profile.gpu.tier = classifyGpuTier(profile.gpu.name, profile.gpu.memoryMb);
    profile.gpu.backendHint = gpuBackendFor(profile.gpu.vendor, profile.os.find("Windows") != std::string::npos);
    profile.gpu.hardwareDecode = profile.gpu.tier >= 1 && profile.gpu.backendHint != "none";
    profile.gpu.hdrCapable = profile.gpu.tier >= 2;
    profile.score = computeScore(profile);
    logInfo("hw", "profile: " + profile.os + " / " + std::to_string(profile.logicalCores) + " threads / " +
                      std::to_string(profile.ramMb) + " MB / gpu tier " + std::to_string(profile.gpu.tier));
    return profile;
}

std::string HardwareProbe::toJson(const HardwareProfile& profile) {
    JsonValue root = JsonValue::object();
    root["os"] = JsonValue(profile.os);
    root["cpu"] = JsonValue(profile.cpuName);
    root["physicalCores"] = JsonValue(profile.physicalCores);
    root["logicalCores"] = JsonValue(profile.logicalCores);
    root["ramMb"] = JsonValue(profile.ramMb);
    root["score"] = JsonValue(profile.score);
    root["laptop"] = JsonValue(profile.laptop);
    root["source"] = JsonValue(profile.source);
    JsonValue gpu = JsonValue::object();
    gpu["name"] = JsonValue(profile.gpu.name);
    gpu["vendor"] = JsonValue(profile.gpu.vendor);
    gpu["memoryMb"] = JsonValue(profile.gpu.memoryMb);
    gpu["tier"] = JsonValue(profile.gpu.tier);
    gpu["backend"] = JsonValue(profile.gpu.backendHint);
    gpu["hardwareDecode"] = JsonValue(profile.gpu.hardwareDecode);
    gpu["hdrCapable"] = JsonValue(profile.gpu.hdrCapable);
    root["gpu"] = gpu;
    JsonValue display = JsonValue::object();
    display["width"] = JsonValue(profile.display.width);
    display["height"] = JsonValue(profile.display.height);
    display["refreshHz"] = JsonValue(profile.display.refreshHz);
    display["dpi"] = JsonValue(profile.display.dpi);
    root["display"] = display;
    return root.dump(2);
}

}  // namespace mss::adaptive
