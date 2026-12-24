#pragma once

#include <string>
#include <vector>

namespace mss::platform {

// One registry value to write under HKEY_CURRENT_USER. An empty `name` means the
// key's default value. Windows 10/11 refuse a silent default change, so these
// entries only register the app and its ProgIDs; the user still picks the
// default in Settings, which the app opens for them.
struct AssociationEntry {
    std::string key;
    std::string name;
    std::string value;
};

struct AssociationPlan {
    std::vector<AssociationEntry> entries;
    std::string capabilitiesKey;  // under HKEY_CURRENT_USER
    // Software\Classes\Applications\<exe name>: what Explorer shows for a
    // program that was never installed, which is the portable build.
    std::string applicationsKey;
    std::vector<std::string> extensions;
};

// mp4 mkv avi mov webm -> video, mp3 flac wav m4a -> audio, srt -> subtitle.
std::vector<std::string> supportedExtensions();
std::string progIdForExtension(const std::string& extension);  // empty when unsupported

AssociationPlan buildAssociationPlan(const std::string& exePath);

}  // namespace mss::platform
