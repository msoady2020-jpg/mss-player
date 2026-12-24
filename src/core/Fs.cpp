#include "mss/core/Fs.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <system_error>
#include <unordered_set>

#include "mss/core/Str.h"

#if defined(_WIN32)
#include <windows.h>
#endif

namespace mss::fs {

namespace stdfs = std::filesystem;

namespace {

const std::unordered_set<std::string>& videoExtensions() {
    static const std::unordered_set<std::string> set = {
        "mp4", "mkv", "avi", "mov", "wmv", "flv", "webm", "m4v", "mpg", "mpeg", "m2ts", "mts", "ts",
        "vob", "ogv", "3gp", "divx", "asf", "rmvb", "rm", "mxf", "f4v", "m2v", "dat", "iso"};
    return set;
}

const std::unordered_set<std::string>& audioExtensions() {
    static const std::unordered_set<std::string> set = {
        "mp3", "flac", "m4a", "aac", "ogg", "oga", "opus", "wav", "wma", "aiff", "aif", "alac", "ape", "mka", "dsf", "dff"};
    return set;
}

const std::unordered_set<std::string>& subtitleExtensions() {
    static const std::unordered_set<std::string> set = {"srt", "vtt", "ass", "ssa", "sub", "sbv", "ttml", "dfxp"};
    return set;
}

bool isHiddenName(const std::string& name) { return !name.empty() && name.front() == '.'; }

bool excludedDir(const std::string& name, const ScanOptions& options) {
    const std::string lower = str::toLower(name);
    if (lower == "$recycle.bin" || lower == "system volume information" || lower == "@eadir" ||
        lower == "node_modules" || lower == ".git" || lower == "lost+found") {
        return true;
    }
    for (const auto& dir : options.excludeDirs) {
        if (str::toLower(dir) == lower) return true;
    }
    return false;
}

bool looksLikeSample(const std::string& name, int64_t size, const ScanOptions& options) {
    if (!options.skipSamples) return false;
    const std::string lower = str::toLower(name);
    if (lower.find("sample") == std::string::npos) return false;
    return size < options.sampleSizeLimit;
}

bool looksLikeTrailer(const std::string& name) {
    const std::string lower = str::toLower(name);
    return lower.find("trailer") != std::string::npos || lower.find("-trailer") != std::string::npos;
}

}  // namespace

std::string toUtf8(const Path& path) {
#if defined(_WIN32)
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
#else
    return path.string();
#endif
}

Path fromUtf8(std::string_view utf8) {
#if defined(_WIN32)
    return Path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()),
                              reinterpret_cast<const char8_t*>(utf8.data()) + utf8.size()));
#else
    return Path(std::string(utf8));
#endif
}

bool exists(const std::string& path) {
    std::error_code ec;
    return stdfs::exists(fromUtf8(path), ec);
}

bool isDirectory(const std::string& path) {
    std::error_code ec;
    return stdfs::is_directory(fromUtf8(path), ec);
}

bool isRegularFile(const std::string& path) {
    std::error_code ec;
    return stdfs::is_regular_file(fromUtf8(path), ec);
}

bool ensureDirectory(const std::string& path) {
    std::error_code ec;
    if (stdfs::is_directory(fromUtf8(path), ec)) return true;
    stdfs::create_directories(fromUtf8(path), ec);
    return !ec;
}

int64_t fileSize(const std::string& path) {
    std::error_code ec;
    const auto size = stdfs::file_size(fromUtf8(path), ec);
    return ec ? 0 : static_cast<int64_t>(size);
}

int64_t modifiedTime(const std::string& path) {
    std::error_code ec;
    const auto t = stdfs::last_write_time(fromUtf8(path), ec);
    if (ec) return 0;
    return static_cast<int64_t>(t.time_since_epoch().count());
}

bool removeFile(const std::string& path) {
    std::error_code ec;
    return stdfs::remove(fromUtf8(path), ec) && !ec;
}

bool readFile(const std::string& path, std::string& out) {
    std::ifstream in(fromUtf8(path), std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0) return false;
    in.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(size));
    if (size > 0) in.read(out.data(), size);
    return in.good() || in.eof();
}

bool writeFileAtomic(const std::string& path, std::string_view data) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(fromUtf8(tmp), std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        if (!out) return false;
    }
    std::error_code ec;
    stdfs::rename(fromUtf8(tmp), fromUtf8(path), ec);
    if (ec) {
        stdfs::remove(fromUtf8(path), ec);
        ec.clear();
        stdfs::rename(fromUtf8(tmp), fromUtf8(path), ec);
    }
    return !ec;
}

std::string readFileOr(const std::string& path, const std::string& fallback) {
    std::string data;
    return readFile(path, data) ? data : fallback;
}

std::string fileName(const std::string& path) { return toUtf8(fromUtf8(path).filename()); }

std::string stem(const std::string& path) { return toUtf8(fromUtf8(path).stem()); }

std::string extensionLower(const std::string& path) {
    std::string ext = toUtf8(fromUtf8(path).extension());
    if (!ext.empty() && ext.front() == '.') ext.erase(ext.begin());
    return str::toLower(ext);
}

std::string parentDir(const std::string& path) { return toUtf8(fromUtf8(path).parent_path()); }

std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    return toUtf8(fromUtf8(a) / fromUtf8(b));
}

std::string absolute(const std::string& path) {
    std::error_code ec;
    const auto abs = stdfs::absolute(fromUtf8(path), ec);
    return ec ? path : toUtf8(abs.lexically_normal());
}

std::string relativeTo(const std::string& path, const std::string& root) {
    std::error_code ec;
    const auto rel = stdfs::relative(fromUtf8(path), fromUtf8(root), ec);
    return ec ? std::string() : toUtf8(rel.lexically_normal());
}

bool samePath(const std::string& a, const std::string& b) {
    std::error_code ec;
    return stdfs::equivalent(fromUtf8(a), fromUtf8(b), ec) && !ec;
}

std::string normalize(const std::string& path) { return toUtf8(fromUtf8(path).lexically_normal()); }

bool isVideoExtension(std::string_view ext) { return videoExtensions().count(std::string(ext)) > 0; }

std::vector<std::string> videoExtensionList() {
    std::vector<std::string> out(videoExtensions().begin(), videoExtensions().end());
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> audioExtensionList() {
    std::vector<std::string> out(audioExtensions().begin(), audioExtensions().end());
    std::sort(out.begin(), out.end());
    return out;
}
bool isAudioExtension(std::string_view ext) { return audioExtensions().count(std::string(ext)) > 0; }
bool isSubtitleExtension(std::string_view ext) { return subtitleExtensions().count(std::string(ext)) > 0; }

bool isMediaFile(const std::string& path) {
    const std::string ext = extensionLower(path);
    return isVideoExtension(ext) || isAudioExtension(ext);
}

bool isSubtitleFile(const std::string& path) { return isSubtitleExtension(extensionLower(path)); }

MediaKind kindOf(const std::string& path) {
    const std::string ext = extensionLower(path);
    if (isVideoExtension(ext)) return MediaKind::Video;
    if (isAudioExtension(ext)) return MediaKind::Audio;
    return MediaKind::Unknown;
}

std::string subtitleSidecarFor(const std::string& mediaPath, const std::string& language) {
    const std::string dir = parentDir(mediaPath);
    const std::string base = stem(mediaPath);
    const std::string lang = language.empty() ? std::string() : ("." + language);
    for (const char* ext : {"srt", "ass", "vtt", "ssa"}) {
        const std::string candidate = join(dir, base + lang + "." + ext);
        if (exists(candidate)) return candidate;
    }
    return {};
}

std::vector<ScannedFile> scanFolder(const std::string& root, const ScanOptions& options,
                                    const std::function<void(size_t)>& progress) {
    std::vector<ScannedFile> out;
    std::error_code ec;
    if (!stdfs::is_directory(fromUtf8(root), ec)) return out;

    const auto flags = options.recursive ? std::filesystem::directory_options::none
                                         : std::filesystem::directory_options::none;
    auto process = [&](const Path& entry, const Path& base) {
        const std::string name = toUtf8(entry.filename());
        if (options.skipHidden && isHiddenName(name)) return;
        if (out.size() >= options.maxFiles) return;
        const int64_t size = fileSize(toUtf8(entry));
        if (size < options.minBytes) return;
        if (looksLikeSample(name, size, options)) return;
        if (options.skipTrailers && looksLikeTrailer(name)) return;
        const MediaKind kind = kindOf(toUtf8(entry));
        if (kind == MediaKind::Unknown) return;
        ScannedFile file;
        file.path = toUtf8(entry);
        file.relativePath = relativeTo(file.path, toUtf8(base));
        file.size = size;
        file.modified = modifiedTime(file.path);
        file.kind = kind;
        out.push_back(std::move(file));
        if (progress) progress(out.size());
    };

    if (options.recursive) {
        std::filesystem::recursive_directory_iterator it(fromUtf8(root), flags, ec);
        std::filesystem::recursive_directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            const Path& entry = it->path();
            const std::string name = toUtf8(entry.filename());
            if (it->is_directory(ec)) {
                if ((options.skipHidden && isHiddenName(name)) || excludedDir(name, options)) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            process(entry, fromUtf8(root));
        }
    } else {
        std::filesystem::directory_iterator it(fromUtf8(root), ec);
        std::filesystem::directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            process(it->path(), fromUtf8(root));
        }
    }

    std::sort(out.begin(), out.end(), [](const ScannedFile& a, const ScannedFile& b) {
        return str::naturalCompare(a.relativePath, b.relativePath) < 0;
    });
    return out;
}

std::vector<std::string> findSidecarSubtitles(const std::string& mediaPath) {
    std::vector<std::string> found;
    const std::string dir = parentDir(mediaPath);
    const std::string base = str::toLower(stem(mediaPath));
    std::error_code ec;
    std::filesystem::directory_iterator it(fromUtf8(dir), ec);
    std::filesystem::directory_iterator end;
    for (; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string name = toUtf8(it->path().filename());
        if (!isSubtitleFile(name)) continue;
        const std::string lower = str::toLower(name);
        if (str::startsWith(lower, base + ".") || str::startsWith(lower, base + "_") || lower == base + "." + extensionLower(name)) {
            found.push_back(toUtf8(it->path()));
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}

std::string executableDir() {
#if defined(_WIN32)
    wchar_t buffer[32768];
    const auto len = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (len > 0) return toUtf8(Path(std::wstring(buffer, len)).parent_path());
#elif defined(__linux__)
    std::error_code linkError;
    const auto target = stdfs::read_symlink("/proc/self/exe", linkError);
    if (!linkError) return toUtf8(target.parent_path());
#endif
    std::error_code ec;
    return toUtf8(stdfs::current_path(ec));
}

std::string userHomeDir() {
#if defined(_WIN32)
    const char* profile = std::getenv("USERPROFILE");
    if (profile && *profile) return profile;
#else
    const char* home = std::getenv("HOME");
    if (home && *home) return home;
#endif
    return executableDir();
}

std::string tempDir() {
    std::error_code ec;
    const auto dir = stdfs::temp_directory_path(ec);
    return ec ? std::string(".") : toUtf8(dir);
}

}  // namespace mss::fs
