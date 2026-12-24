#pragma once

#include <optional>
#include <string>
#include <vector>

#include "mss/core/Types.h"
#include "mss/library/Bookmarks.h"
#include "mss/library/Database.h"

namespace mss::library {

struct MediaRecord {
    int64_t id = 0;
    std::string path;
    std::string folder;
    std::string relPath;
    std::string name;
    MediaKind kind = MediaKind::Unknown;
    std::string title;
    std::string normalizedTitle;
    int year = 0;
    int season = 0;
    int episode = 0;
    int episodeEnd = 0;
    std::string quality;
    std::string source;
    std::string videoCodec;
    std::string audioCodec;
    std::string edition;
    std::string releaseGroup;
    std::string container;
    int64_t size = 0;
    int64_t mtime = 0;
    double duration = 0.0;
    int width = 0;
    int height = 0;
    double fps = 0.0;
    int64_t bitrate = 0;
    int audioChannels = 0;
    int bitDepth = 8;
    bool hdr = false;
    int64_t addedAt = 0;
    int64_t lastPlayed = 0;
    int playCount = 0;
    double position = 0.0;
    bool finished = false;
    bool favorite = false;
    bool missing = false;
    std::string thumb;
    std::vector<std::string> subtitles;
    int audioTrack = -1;
    int subtitleTrack = -1;
    double playbackRate = 1.0;
    double volume = -1.0;      // -1 = follow the global volume
    double subtitleDelay = 0.0;

    [[nodiscard]] bool isEpisode() const { return season > 0 && episode > 0; }
    [[nodiscard]] std::string displayTitle() const;
    [[nodiscard]] double progressPercent() const {
        return duration > 0.0 ? std::min(100.0, std::max(0.0, position / duration * 100.0)) : 0.0;
    }
    [[nodiscard]] bool resumable() const { return !finished && position > 5.0 && duration > 0.0; }
};

struct FolderRecord {
    int64_t id = 0;
    std::string path;
    int64_t addedAt = 0;
    int64_t lastScan = 0;
    bool recursive = true;
    int itemCount = 0;
};

struct PlaylistRecord {
    int64_t id = 0;
    std::string name;
    int64_t createdAt = 0;
    std::vector<int64_t> items;
};

struct HistoryEntry {
    int64_t id = 0;
    int64_t mediaId = 0;
    std::string title;
    int64_t startedAt = 0;
    int64_t endedAt = 0;
    double position = 0.0;
    double duration = 0.0;
};

struct LibraryFilter {
    std::string query;
    MediaKind kind = MediaKind::Unknown;   // Unknown = all
    bool favoritesOnly = false;
    bool unplayedOnly = false;
    bool episodesOnly = false;
    bool moviesOnly = false;
    std::string sortBy = "added";          // added | name | duration | size | lastPlayed | progress
    bool descending = true;
    int limit = 0;                          // 0 = no limit
    int offset = 0;
};

// Persistent library: media index, resume points, per-file settings, folders,
// playlists and watch history. All state lives in one SQLite file.
class Repository {
public:
    Repository() = default;

    bool open(const std::string& databasePath, std::string& error);
    void close();
    [[nodiscard]] bool isOpen() const { return db_.isOpen(); }

    int64_t upsert(const MediaRecord& record, std::string* error = nullptr);
    bool update(const MediaRecord& record);
    [[nodiscard]] std::optional<MediaRecord> findById(int64_t id);
    [[nodiscard]] std::optional<MediaRecord> findByPath(const std::string& path);
    [[nodiscard]] std::vector<MediaRecord> list(const LibraryFilter& filter = {});
    [[nodiscard]] std::vector<MediaRecord> continueWatching(int limit = 12);
    [[nodiscard]] std::vector<MediaRecord> recentlyPlayed(int limit = 8);
    [[nodiscard]] std::vector<MediaRecord> favorites(int limit = 8);
    [[nodiscard]] std::vector<MediaRecord> episodesOf(const std::string& seriesKey, int season);
    [[nodiscard]] int64_t count();
    [[nodiscard]] double totalDuration();

    bool remove(int64_t id);
    bool removeMissing();
    bool markMissing(int64_t id, bool missing = true);
    bool updateProgress(int64_t id, double position, double duration, int64_t when);
    bool setFavorite(int64_t id, bool favorite);
    bool setThumbnail(int64_t id, const std::string& path);
    bool setTrackSelection(int64_t id, int audioTrack, int subtitleTrack);
    bool setPlaybackSettings(int64_t id, double rate, double volume, double subtitleDelay);
    bool setFileSettings(int64_t id, const std::string& json);
    [[nodiscard]] std::string fileSettings(int64_t id);

    // Cinema Vault: bookmarks stored in the library database.
    int64_t addBookmark(int64_t mediaId, const std::string& path, double positionSec, const std::string& note,
                        const std::string& thumbPath);
    bool removeBookmark(int64_t id);
    [[nodiscard]] std::vector<Bookmark> bookmarks(int64_t mediaId);

    int64_t addFolder(const std::string& path, bool recursive = true, std::string* error = nullptr);
    [[nodiscard]] std::vector<FolderRecord> folders();
    bool removeFolder(int64_t id);
    bool touchFolder(int64_t id, int64_t when);

    int64_t createPlaylist(const std::string& name, std::string* error = nullptr);
    bool renamePlaylist(int64_t id, const std::string& name);
    bool deletePlaylist(int64_t id);
    [[nodiscard]] std::vector<PlaylistRecord> playlists();
    bool addToPlaylist(int64_t playlistId, int64_t mediaId);
    bool removeFromPlaylist(int64_t playlistId, int64_t mediaId);
    [[nodiscard]] std::vector<MediaRecord> playlistItems(int64_t playlistId);

    int64_t addHistory(int64_t mediaId, double position, double duration);
    [[nodiscard]] std::vector<HistoryEntry> history(int limit = 100);
    bool clearHistory();
    bool clearLibrary();

    [[nodiscard]] Database& database() { return db_; }

private:
    bool migrate(std::string& error);
    MediaRecord readRow(Database::Statement& stmt);
    std::vector<MediaRecord> query(const std::string& sql);

    Database db_;
};

std::string mediaKindToString(MediaKind kind);
MediaKind mediaKindFromString(const std::string& value);

}  // namespace mss::library
