#pragma once

#include <string>
#include <vector>

#include "mss/core/Types.h"
#include "mss/library/Repository.h"

namespace mss::library {

// Result of interpreting a file or folder name. The organizer never renames
// anything on disk; it only derives labels, grouping keys and metadata.
struct ParsedName {
    MediaKind kind = MediaKind::Unknown;
    bool isEpisode = false;
    bool isSample = false;
    bool isTrailer = false;
    bool isExtra = false;
    std::string title;              // cleaned title, original casing
    std::string normalizedTitle;    // lower-case, punctuation-free (grouping key)
    int year = 0;
    int season = 0;
    int episode = 0;
    int episodeEnd = 0;             // for S01E01E02 / S01E01-E03
    std::string quality;            // 2160p, 1080p, 720p ...
    std::string source;             // WEB-DL, BluRay, HDTV, Remux ...
    std::string videoCodec;         // x265, h264, AV1 ...
    std::string audioCodec;         // DDP5.1, DTS, AAC ...
    std::string edition;            // Director's Cut, Extended ...
    std::string releaseGroup;
    std::vector<std::string> tags;

    [[nodiscard]] bool valid() const { return !title.empty(); }
    [[nodiscard]] std::string seasonEpisodeTag() const;
    [[nodiscard]] std::string displayTitle() const;   // "[TV] Breaking Bad S01E02"
    [[nodiscard]] std::string seriesKey() const;      // grouping key for the library
};

ParsedName parseFileName(const std::string& fileNameOrPath);

// Reference-compatible one-line label, kept for the tests and the list view.
std::string libraryLabel(const std::string& stem);

// "Season 2", "S02", "Series 2" -> 2; 0 when the folder is not a season folder.
int seasonFromFolderName(const std::string& folderName);

// Walks up from a file to find the show folder and season, tolerating layouts
// such as "Show/Season 1/Show.S01E02.mkv" or "Show/Show.S01E02.mkv".
void inferSeriesContext(const std::string& filePath, ParsedName& parsed);

// True when two parsed items belong to the same show.
bool sameSeries(const ParsedName& a, const ParsedName& b);

std::string humanizeBytes(int64_t bytes);

// ---- moving files on disk ------------------------------------------------
// The organizer never moves anything on its own: planRenames only computes the
// target path, the caller shows it, and applyRenames runs after an explicit
// confirmation.
struct RenameEntry {
    int64_t mediaId = 0;
    std::string source;
    std::string target;
    bool conflict = false;   // the target already exists, or two files want it
};

// Groups movies under "Movies" and episodes under "TV Shows/<series>/Season NN".
// Files that are already in the right place produce an entry whose source and
// target are equal, so the preview can say "already organised".
std::vector<RenameEntry> planRenames(const std::vector<MediaRecord>& records, const std::string& root);

// Moves the entries that are not in conflict. Stops at the first failure and
// reports it. `done` holds what was moved, so the caller can fix the database.
bool applyRenames(const std::vector<RenameEntry>& plan, std::vector<RenameEntry>& done, std::string& error);

// Characters Windows rejects in a file name are replaced with '-'.
std::string sanitizeForFileSystem(const std::string& name);

}  // namespace mss::library
