#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "mss/core/Types.h"

namespace mss::fs {

using Path = std::filesystem::path;

std::string toUtf8(const Path& path);
Path fromUtf8(std::string_view utf8);

bool exists(const std::string& path);
bool isDirectory(const std::string& path);
bool isRegularFile(const std::string& path);
bool ensureDirectory(const std::string& path);
int64_t fileSize(const std::string& path);
int64_t modifiedTime(const std::string& path);
bool removeFile(const std::string& path);

bool readFile(const std::string& path, std::string& out);
bool writeFileAtomic(const std::string& path, std::string_view data);
std::string readFileOr(const std::string& path, const std::string& fallback = {});

std::string fileName(const std::string& path);
std::string stem(const std::string& path);
std::string extensionLower(const std::string& path);
std::string parentDir(const std::string& path);
std::string join(const std::string& a, const std::string& b);
std::string absolute(const std::string& path);
std::string relativeTo(const std::string& path, const std::string& root);
bool samePath(const std::string& a, const std::string& b);
std::string normalize(const std::string& path);

bool isVideoExtension(std::string_view ext);
bool isAudioExtension(std::string_view ext);

// Every extension the player accepts, sorted. The file dialog builds its
// filter from these, so the picker can never hide a file the app can play.
std::vector<std::string> videoExtensionList();
std::vector<std::string> audioExtensionList();
bool isSubtitleExtension(std::string_view ext);
bool isMediaFile(const std::string& path);
bool isSubtitleFile(const std::string& path);
MediaKind kindOf(const std::string& path);
std::string subtitleSidecarFor(const std::string& mediaPath, const std::string& language = {});

struct ScanOptions {
    bool recursive = true;
    bool skipHidden = true;
    bool skipSamples = true;
    bool skipTrailers = false;
    int64_t minBytes = 16 * 1024;          // ignore stubs and thumbnails
    int64_t sampleSizeLimit = 60LL * 1024 * 1024;
    size_t maxFiles = 200000;
    std::vector<std::string> excludeDirs;
};

struct ScannedFile {
    std::string path;
    std::string relativePath;
    int64_t size = 0;
    int64_t modified = 0;
    MediaKind kind = MediaKind::Unknown;
};

// Walks a folder, returning media files in a stable (natural) order. Symlinks are
// not followed, so a library can never loop back on itself.
std::vector<ScannedFile> scanFolder(const std::string& root, const ScanOptions& options = {},
                                    const std::function<void(size_t)>& progress = {});

// Finds sidecar subtitles for a media file: same stem, plus language-tagged ones
// such as "Movie.ar.srt".
std::vector<std::string> findSidecarSubtitles(const std::string& mediaPath);

std::string executableDir();
std::string userHomeDir();
std::string tempDir();

}  // namespace mss::fs
