#include "mss/library/Organizer.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <regex>
#include <sstream>

#include "mss/core/Fs.h"
#include "mss/core/Str.h"

namespace mss::library {
namespace {

const std::vector<std::string>& qualityTokens() {
    static const std::vector<std::string> tokens = {"2160p", "1080p", "1080i", "720p", "576p", "480p", "4k", "uhd", "8k"};
    return tokens;
}

const std::vector<std::string>& sourceTokens() {
    static const std::vector<std::string> tokens = {
        "web-dl", "webdl", "webrip", "web", "bluray", "blu-ray", "bdrip", "brrip", "remux", "hdtv",
        "dvdrip", "dvd", "hdrip", "cam", "ts", "telesync", "hdcam", "amzn", "nf", "dsnp", "hmax", "atvp"};
    return tokens;
}

const std::vector<std::string>& videoCodecTokens() {
    static const std::vector<std::string> tokens = {"x265", "x264", "h265", "h264", "hevc", "avc", "av1", "vp9",
                                                    "mpeg2", "divx", "xvid", "10bit", "8bit"};
    return tokens;
}

const std::vector<std::string>& audioTokens() {
    static const std::vector<std::string> tokens = {"ddp5", "dd5", "ddp", "dd+", "dts-hd", "dtsx", "dts", "truehd",
                                                    "atmos", "aac", "ac3", "flac", "opus", "mp3", "5.1", "7.1", "2.0"};
    return tokens;
}

bool containsToken(const std::string& lower, const std::string& token) {
    const size_t pos = lower.find(token);
    if (pos == std::string::npos) return false;
    const bool leftOk = pos == 0 || !std::isalnum(static_cast<unsigned char>(lower[pos - 1]));
    const size_t end = pos + token.size();
    const bool rightOk = end >= lower.size() || !std::isalnum(static_cast<unsigned char>(lower[end]));
    return leftOk && rightOk;
}

std::string cleanTitle(std::string text) {
    for (char& c : text) {
        if (c == '.' || c == '_') c = ' ';
    }
    text = str::replaceAll(text, "  ", " ");
    text = str::collapseSpaces(text);
    // Trim separators and bracket leftovers from both ends.
    while (!text.empty() && (text.back() == '-' || text.back() == ' ' || text.back() == '(' || text.back() == '[')) {
        text.pop_back();
    }
    while (!text.empty() && (text.front() == '-' || text.front() == ' ' || text.front() == '(' || text.front() == '[')) {
        text.erase(text.begin());
    }
    return text;
}

std::string normalizeTitle(const std::string& title) {
    std::string out;
    out.reserve(title.size());
    for (const char c : str::toLower(title)) {
        if (std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80) out.push_back(c);
        else if (c == ' ') out.push_back(' ');
    }
    return str::collapseSpaces(out);
}

bool isYearToken(const std::string& token) {
    if (token.size() != 4) return false;
    for (const char c : token) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    const int value = std::atoi(token.c_str());
    return value >= 1900 && value <= 2099;
}

// Finds a release year that is not part of a longer number (2049 in a title).
int findYear(const std::string& text, size_t* position = nullptr) {
    static const std::regex yearRe(R"((^|[^0-9])((?:19|20)\d{2})([^0-9pPxXiI]|$))");
    std::smatch match;
    std::string remaining = text;
    size_t offset = 0;
    int lastYear = 0;
    size_t lastPos = 0;
    while (std::regex_search(remaining, match, yearRe)) {
        const std::string token = match[2].str();
        const int value = std::atoi(token.c_str());
        lastYear = value;
        lastPos = offset + static_cast<size_t>(match.position(2));
        const size_t advance = static_cast<size_t>(match.position(2) + match[2].length());
        remaining = remaining.substr(advance);
        offset += advance;
    }
    if (lastYear && position) *position = lastPos;
    return lastYear;
}

}  // namespace

std::string ParsedName::seasonEpisodeTag() const {
    if (!isEpisode) return {};
    char buf[24];
    if (episodeEnd > episode) {
        std::snprintf(buf, sizeof buf, "S%02dE%02d-E%02d", season, episode, episodeEnd);
    } else {
        std::snprintf(buf, sizeof buf, "S%02dE%02d", season, episode);
    }
    return buf;
}

std::string ParsedName::displayTitle() const {
    if (isEpisode) {
        return "[TV] " + title + " " + seasonEpisodeTag();
    }
    if (!isEpisode && year > 0 && kind != MediaKind::Audio) {
        return "[Movie] " + title + " (" + std::to_string(year) + ")";
    }
    return std::string(kind == MediaKind::Audio ? "[Audio] " : "[Video] ") + title;
}

std::string ParsedName::seriesKey() const {
    if (!isEpisode) return normalizedTitle;
    return normalizedTitle + "|s" + std::to_string(season);
}

ParsedName parseFileName(const std::string& fileNameOrPath) {
    ParsedName parsed;
    parsed.kind = fs::kindOf(fileNameOrPath);
    std::string name = fs::stem(fs::fileName(fileNameOrPath));
    if (name.empty()) name = fileNameOrPath;

    const std::string lower = str::toLower(name);
    parsed.isSample = lower.find("sample") != std::string::npos;
    parsed.isTrailer = lower.find("trailer") != std::string::npos;
    parsed.isExtra = lower.find("featurette") != std::string::npos || lower.find("behind the scenes") != std::string::npos ||
                     lower.find("deleted scene") != std::string::npos;

    // --- episode patterns -------------------------------------------------
    static const std::regex seasonEpisode(R"((?:^|[^a-z0-9])s(\d{1,2})[ ._-]?e(\d{1,3})(?:[ ._-]?e?(\d{1,3}))?)",
                                          std::regex::icase);
    static const std::regex nXm(R"((?:^|[^a-z0-9])(\d{1,2})x(\d{2,3})(?:[^0-9]|$))", std::regex::icase);
    static const std::regex seasonWord(R"(\bseason[ ._-]?(\d{1,2})[ ._-]*(?:episode|ep)[ ._-]?(\d{1,3})\b)",
                                       std::regex::icase);
    static const std::regex epWord(R"((?:^|[^a-z0-9])(?:ep|e)(\d{1,3})(?:[^0-9]|$))", std::regex::icase);

    std::smatch match;
    size_t cutAt = std::string::npos;
    if (std::regex_search(name, match, seasonEpisode)) {
        parsed.isEpisode = true;
        parsed.season = std::atoi(match[1].str().c_str());
        parsed.episode = std::atoi(match[2].str().c_str());
        if (match[3].matched) {
            const int second = std::atoi(match[3].str().c_str());
            if (second > parsed.episode && second - parsed.episode < 30) parsed.episodeEnd = second;
        }
        cutAt = static_cast<size_t>(match.position(0));
    } else if (std::regex_search(name, match, seasonWord)) {
        parsed.isEpisode = true;
        parsed.season = std::atoi(match[1].str().c_str());
        parsed.episode = std::atoi(match[2].str().c_str());
        cutAt = static_cast<size_t>(match.position(0));
    } else if (std::regex_search(name, match, nXm)) {
        parsed.isEpisode = true;
        parsed.season = std::atoi(match[1].str().c_str());
        parsed.episode = std::atoi(match[2].str().c_str());
        cutAt = static_cast<size_t>(match.position(0));
    } else if (std::regex_search(name, match, epWord)) {
        parsed.isEpisode = true;
        parsed.season = 0;
        parsed.episode = std::atoi(match[1].str().c_str());
        cutAt = static_cast<size_t>(match.position(0));
    }

    // --- release tags -----------------------------------------------------
    auto takeTag = [&](const std::vector<std::string>& tokens, std::string& target) {
        for (const auto& token : tokens) {
            if (containsToken(lower, token)) {
                if (target.empty()) target = token;
                parsed.tags.push_back(token);
            }
        }
    };
    takeTag(qualityTokens(), parsed.quality);
    takeTag(sourceTokens(), parsed.source);
    takeTag(videoCodecTokens(), parsed.videoCodec);
    takeTag(audioTokens(), parsed.audioCodec);

    if (lower.find("director's cut") != std::string::npos || lower.find("directors.cut") != std::string::npos) {
        parsed.edition = "Director's Cut";
    } else if (lower.find("extended") != std::string::npos) {
        parsed.edition = "Extended";
    } else if (lower.find("remastered") != std::string::npos) {
        parsed.edition = "Remastered";
    }

    // --- title ------------------------------------------------------------
    std::string head = cutAt == std::string::npos ? name : name.substr(0, cutAt);
    if (!parsed.isEpisode) {
        // For movies, drop everything from the first release tag onwards.
        size_t firstTag = std::string::npos;
        for (const auto& tag : parsed.tags) {
            const size_t pos = str::toLower(head).find(tag);
            if (pos != std::string::npos && (firstTag == std::string::npos || pos < firstTag)) firstTag = pos;
        }
        if (firstTag != std::string::npos && firstTag > 2) head = head.substr(0, firstTag);
    }

    size_t yearPos = std::string::npos;
    parsed.year = findYear(head, &yearPos);
    if (parsed.year > 0) {
        head = head.substr(0, yearPos);
    }
    // A bracketed year in the original name is kept out of the title.
    head = std::regex_replace(head, std::regex(R"(\(\s*\)|\[\s*\])"), " ");
    parsed.title = cleanTitle(head);
    if (parsed.title.empty()) {
        parsed.title = cleanTitle(name);
    }
    parsed.normalizedTitle = normalizeTitle(parsed.title);

    // Release group: the trailing "-GROUP" segment.
    const size_t dash = name.rfind('-');
    if (dash != std::string::npos && dash + 1 < name.size()) {
        const std::string tail = name.substr(dash + 1);
        if (tail.size() <= 20 && tail.find(' ') == std::string::npos) parsed.releaseGroup = tail;
    }

    return parsed;
}

std::string libraryLabel(const std::string& stem) {
    const ParsedName parsed = parseFileName(stem);
    return parsed.displayTitle();
}

int seasonFromFolderName(const std::string& folderName) {
    const std::string lower = str::toLower(folderName);
    static const std::regex seasonRe(R"((?:season|series|s)[ ._-]*(\d{1,2}))");
    std::smatch match;
    if (std::regex_search(lower, match, seasonRe)) {
        const int season = std::atoi(match[1].str().c_str());
        if (season >= 0 && season <= 99) return season;
    }
    if (lower.size() <= 3 && std::all_of(lower.begin(), lower.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
        return std::atoi(lower.c_str());
    }
    return 0;
}

void inferSeriesContext(const std::string& filePath, ParsedName& parsed) {
    if (!parsed.isEpisode) return;
    std::string dir = fs::parentDir(filePath);
    int depth = 0;
    while (!dir.empty() && depth < 3) {
        const std::string folder = fs::fileName(dir);
        if (folder.empty()) break;
        const int season = seasonFromFolderName(folder);
        if (season > 0) {
            if (parsed.season == 0) parsed.season = season;
            dir = fs::parentDir(dir);
            ++depth;
            continue;
        }
        // The first non-season folder above the file is the show folder.
        if (parsed.season > 0 && parsed.title.empty()) {
            parsed.title = cleanTitle(folder);
            parsed.normalizedTitle = normalizeTitle(parsed.title);
        }
        break;
    }
}

bool sameSeries(const ParsedName& a, const ParsedName& b) {
    return !a.normalizedTitle.empty() && a.normalizedTitle == b.normalizedTitle;
}

std::string humanizeBytes(int64_t bytes) { return str::formatBytes(bytes); }

std::string sanitizeForFileSystem(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (const char c : name) {
        switch (c) {
            case '<': case '>': case ':': case '"': case '/': case '\\': case '|': case '?': case '*':
                out.push_back('-');
                break;
            default:
                out.push_back(c);
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    if (out.empty()) out = "untitled";
    return out;
}

namespace {

std::string padded(int value) {
    char buffer[8];
    std::snprintf(buffer, sizeof buffer, "%02d", value);
    return buffer;
}

std::string targetName(const MediaRecord& record) {
    if (record.isEpisode()) {
        std::string name = sanitizeForFileSystem(record.title.empty() ? record.name : record.title);
        name += " - S" + padded(record.season) + "E" + padded(record.episode);
        if (!record.quality.empty()) name += " - " + sanitizeForFileSystem(record.quality);
        return name;
    }
    std::string name = sanitizeForFileSystem(record.title.empty() ? record.name : record.title);
    if (record.year > 0) name += " (" + std::to_string(record.year) + ")";
    if (!record.quality.empty()) name += " - " + sanitizeForFileSystem(record.quality);
    return name;
}

}  // namespace

std::vector<RenameEntry> planRenames(const std::vector<MediaRecord>& records, const std::string& root) {
    std::vector<RenameEntry> plan;
    plan.reserve(records.size());
    std::vector<std::string> claimed;

    for (const auto& record : records) {
        if (record.path.empty() || record.missing) continue;
        const std::string extension = fs::extensionLower(record.path);

        std::string directory;
        if (record.isEpisode()) {
            const std::string series = sanitizeForFileSystem(record.title.empty() ? record.name : record.title);
            directory = fs::join(fs::join(fs::join(root, "TV Shows"), series), "Season " + padded(record.season));
        } else {
            directory = fs::join(root, "Movies");
        }

        std::string fileName = targetName(record);
        if (!extension.empty()) fileName += "." + extension;

        RenameEntry entry;
        entry.mediaId = record.id;
        entry.source = record.path;
        entry.target = fs::join(directory, fileName);
        if (!fs::samePath(entry.source, entry.target)) {
            entry.conflict = fs::exists(entry.target);
            for (const auto& taken : claimed) {
                if (fs::samePath(taken, entry.target)) entry.conflict = true;
            }
        }
        claimed.push_back(entry.target);
        plan.push_back(entry);
    }
    return plan;
}

bool applyRenames(const std::vector<RenameEntry>& plan, std::vector<RenameEntry>& done, std::string& error) {
    done.clear();
    error.clear();
    for (const auto& entry : plan) {
        if (entry.conflict) continue;
        if (fs::samePath(entry.source, entry.target)) continue;
        if (!fs::isRegularFile(entry.source)) {
            error = "missing source: " + entry.source;
            return false;
        }
        if (fs::exists(entry.target)) {
            error = "target already exists: " + entry.target;
            return false;
        }
        const std::string directory = fs::parentDir(entry.target);
        if (!directory.empty() && !fs::ensureDirectory(directory)) {
            error = "cannot create folder: " + directory;
            return false;
        }
        std::error_code ec;
        std::filesystem::rename(fs::fromUtf8(entry.source), fs::fromUtf8(entry.target), ec);
        if (ec) {
            // Different volume: copy, then remove the original.
            std::error_code copyError;
            std::filesystem::copy_file(fs::fromUtf8(entry.source), fs::fromUtf8(entry.target),
                                       std::filesystem::copy_options::overwrite_existing, copyError);
            if (copyError) {
                error = "cannot move " + entry.source + ": " + copyError.message();
                return false;
            }
            std::filesystem::remove(fs::fromUtf8(entry.source), copyError);
        }
        done.push_back(entry);
    }
    return true;
}

}  // namespace mss::library
