#pragma once

#include <string>
#include <vector>

#include "mss/core/Types.h"

namespace mss::media {

// What the machine can do with this file right now.
struct PassportContext {
    int displayHeight = 1080;
    bool hardwareDecode = true;   // a hardware decoder was actually used
    bool softwareRendering = false;
};

// A per-file report built from ffprobe facts: what the file really is, how well
// this machine can play it, and which settings fit it. Pure, so the numbers and
// wording are unit-tested rather than guessed in the UI.
struct Passport {
    std::string resolutionClass;   // "4K", "1080p", "720p", "SD"
    std::string resolution;        // "1920x1080"
    std::string videoCodec;
    std::string audioCodec;
    std::string container;
    std::string pixelFormat;
    std::string colorPrimaries;
    std::string colorTransfer;
    double fps = 0.0;
    int64_t bitrate = 0;
    int64_t sizeBytes = 0;
    double durationSec = 0.0;
    int audioTracks = 0;
    int subtitleTracks = 0;
    bool hdr = false;
    int compatibility = 0;         // 0..100
    std::string verdict;           // "plays natively" / "plays with tone mapping" / "may stutter"
    std::vector<std::string> facts;
    std::vector<std::string> suggestions;

    [[nodiscard]] std::string toText() const;   // saved next to the library and shown in the dialog
};

Passport buildPassport(const MediaInfo& info, const PassportContext& context);

}  // namespace mss::media
