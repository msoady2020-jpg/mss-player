#include "mss/library/Repository.h"

#include <ctime>

#include <algorithm>
#include <sstream>

#include "mss/core/Log.h"
#include "mss/core/Str.h"
#include "mss/core/Time.h"
#include "mss/library/Organizer.h"

namespace mss::library {
namespace {

const char* kSelect =
    "SELECT id,path,folder,rel_path,name,kind,title,normalized_title,year,season,episode,episode_end,"
    "quality,source,video_codec,audio_codec,edition,release_group,container,size,mtime,duration,width,height,"
    "fps,bitrate,audio_channels,bit_depth,hdr,added_at,last_played,play_count,position,finished,favorite,"
    "missing,thumb,subtitles,audio_track,subtitle_track,playback_rate,volume,subtitle_delay FROM media";

std::string joinSubtitles(const std::vector<std::string>& paths) {
    std::string out;
    for (const auto& path : paths) {
        if (!out.empty()) out.push_back('\n');
        out += path;
    }
    return out;
}

std::vector<std::string> splitSubtitles(const std::string& value) {
    std::vector<std::string> out;
    for (const auto& part : str::split(value, '\n')) {
        if (!part.empty()) out.push_back(part);
    }
    return out;
}

}  // namespace

std::string mediaKindToString(MediaKind kind) {
    switch (kind) {
        case MediaKind::Video: return "video";
        case MediaKind::Audio: return "audio";
        default: return "unknown";
    }
}

MediaKind mediaKindFromString(const std::string& value) {
    if (value == "video") return MediaKind::Video;
    if (value == "audio") return MediaKind::Audio;
    return MediaKind::Unknown;
}

std::string MediaRecord::displayTitle() const {
    if (!title.empty()) {
        if (isEpisode()) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "S%02dE%02d", season, episode);
            return title + " " + buf;
        }
        if (year > 0) return title + " (" + std::to_string(year) + ")";
        return title;
    }
    return name;
}

bool Repository::open(const std::string& databasePath, std::string& error) {
    if (!db_.open(databasePath, error)) return false;
    return migrate(error);
}

void Repository::close() { db_.close(); }

bool Repository::migrate(std::string& error) {
    const int version = db_.userVersion();
    if (version >= 1) return true;

    std::ostringstream sql;
    sql << "CREATE TABLE IF NOT EXISTS media ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "path TEXT NOT NULL UNIQUE,"
           "folder TEXT NOT NULL DEFAULT '',"
           "rel_path TEXT NOT NULL DEFAULT '',"
           "name TEXT NOT NULL DEFAULT '',"
           "kind TEXT NOT NULL DEFAULT 'unknown',"
           "title TEXT NOT NULL DEFAULT '',"
           "normalized_title TEXT NOT NULL DEFAULT '',"
           "year INTEGER NOT NULL DEFAULT 0,"
           "season INTEGER NOT NULL DEFAULT 0,"
           "episode INTEGER NOT NULL DEFAULT 0,"
           "episode_end INTEGER NOT NULL DEFAULT 0,"
           "quality TEXT NOT NULL DEFAULT '',"
           "source TEXT NOT NULL DEFAULT '',"
           "video_codec TEXT NOT NULL DEFAULT '',"
           "audio_codec TEXT NOT NULL DEFAULT '',"
           "edition TEXT NOT NULL DEFAULT '',"
           "release_group TEXT NOT NULL DEFAULT '',"
           "container TEXT NOT NULL DEFAULT '',"
           "size INTEGER NOT NULL DEFAULT 0,"
           "mtime INTEGER NOT NULL DEFAULT 0,"
           "duration REAL NOT NULL DEFAULT 0,"
           "width INTEGER NOT NULL DEFAULT 0,"
           "height INTEGER NOT NULL DEFAULT 0,"
           "fps REAL NOT NULL DEFAULT 0,"
           "bitrate INTEGER NOT NULL DEFAULT 0,"
           "audio_channels INTEGER NOT NULL DEFAULT 0,"
           "bit_depth INTEGER NOT NULL DEFAULT 8,"
           "hdr INTEGER NOT NULL DEFAULT 0,"
           "added_at INTEGER NOT NULL DEFAULT 0,"
           "last_played INTEGER NOT NULL DEFAULT 0,"
           "play_count INTEGER NOT NULL DEFAULT 0,"
           "position REAL NOT NULL DEFAULT 0,"
           "finished INTEGER NOT NULL DEFAULT 0,"
           "favorite INTEGER NOT NULL DEFAULT 0,"
           "missing INTEGER NOT NULL DEFAULT 0,"
           "thumb TEXT NOT NULL DEFAULT '',"
           "subtitles TEXT NOT NULL DEFAULT '',"
           "audio_track INTEGER NOT NULL DEFAULT -1,"
           "subtitle_track INTEGER NOT NULL DEFAULT -1,"
           "playback_rate REAL NOT NULL DEFAULT 1,"
           "volume REAL NOT NULL DEFAULT -1,"
           "subtitle_delay REAL NOT NULL DEFAULT 0"
           ");"
           "CREATE INDEX IF NOT EXISTS idx_media_added ON media(added_at);"
           "CREATE INDEX IF NOT EXISTS idx_media_series ON media(normalized_title, season, episode);"
           "CREATE INDEX IF NOT EXISTS idx_media_played ON media(last_played);"
           "CREATE TABLE IF NOT EXISTS folders ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "path TEXT NOT NULL UNIQUE,"
           "added_at INTEGER NOT NULL DEFAULT 0,"
           "last_scan INTEGER NOT NULL DEFAULT 0,"
           "recursive INTEGER NOT NULL DEFAULT 1"
           ");"
           "CREATE TABLE IF NOT EXISTS playlists ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "name TEXT NOT NULL,"
           "created_at INTEGER NOT NULL DEFAULT 0"
           ");"
           "CREATE TABLE IF NOT EXISTS playlist_items ("
           "playlist_id INTEGER NOT NULL,"
           "media_id INTEGER NOT NULL,"
           "position INTEGER NOT NULL DEFAULT 0,"
           "PRIMARY KEY (playlist_id, media_id),"
           "FOREIGN KEY (playlist_id) REFERENCES playlists(id) ON DELETE CASCADE,"
           "FOREIGN KEY (media_id) REFERENCES media(id) ON DELETE CASCADE"
           ");"
           "CREATE TABLE IF NOT EXISTS watch_history ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "media_id INTEGER NOT NULL,"
           "started_at INTEGER NOT NULL DEFAULT 0,"
           "ended_at INTEGER NOT NULL DEFAULT 0,"
           "position REAL NOT NULL DEFAULT 0,"
           "duration REAL NOT NULL DEFAULT 0"
           ");"
           "CREATE INDEX IF NOT EXISTS idx_history_media ON watch_history(media_id, started_at);"
           "CREATE TABLE IF NOT EXISTS file_settings ("
           "media_id INTEGER PRIMARY KEY,"
           "json TEXT NOT NULL DEFAULT '{}'"
           ");"
           "CREATE TABLE IF NOT EXISTS bookmarks ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "media_id INTEGER NOT NULL DEFAULT 0,"
           "path TEXT NOT NULL DEFAULT '',"
           "position REAL NOT NULL DEFAULT 0,"
           "note TEXT NOT NULL DEFAULT '',"
           "thumb TEXT NOT NULL DEFAULT '',"
           "created_at INTEGER NOT NULL DEFAULT 0"
           ");"
           "CREATE INDEX IF NOT EXISTS idx_bookmarks_media ON bookmarks(media_id);";

    if (!db_.exec(sql.str(), error)) return false;
    db_.setUserVersion(1);
    logInfo("db", "schema migrated to version 1");
    return true;
}

MediaRecord Repository::readRow(Database::Statement& stmt) {
    MediaRecord record;
    record.id = stmt.columnInt64(0);
    record.path = stmt.columnText(1);
    record.folder = stmt.columnText(2);
    record.relPath = stmt.columnText(3);
    record.name = stmt.columnText(4);
    record.kind = mediaKindFromString(stmt.columnText(5));
    record.title = stmt.columnText(6);
    record.normalizedTitle = stmt.columnText(7);
    record.year = stmt.columnInt(8);
    record.season = stmt.columnInt(9);
    record.episode = stmt.columnInt(10);
    record.episodeEnd = stmt.columnInt(11);
    record.quality = stmt.columnText(12);
    record.source = stmt.columnText(13);
    record.videoCodec = stmt.columnText(14);
    record.audioCodec = stmt.columnText(15);
    record.edition = stmt.columnText(16);
    record.releaseGroup = stmt.columnText(17);
    record.container = stmt.columnText(18);
    record.size = stmt.columnInt64(19);
    record.mtime = stmt.columnInt64(20);
    record.duration = stmt.columnDouble(21);
    record.width = stmt.columnInt(22);
    record.height = stmt.columnInt(23);
    record.fps = stmt.columnDouble(24);
    record.bitrate = stmt.columnInt64(25);
    record.audioChannels = stmt.columnInt(26);
    record.bitDepth = stmt.columnInt(27);
    record.hdr = stmt.columnBool(28);
    record.addedAt = stmt.columnInt64(29);
    record.lastPlayed = stmt.columnInt64(30);
    record.playCount = stmt.columnInt(31);
    record.position = stmt.columnDouble(32);
    record.finished = stmt.columnBool(33);
    record.favorite = stmt.columnBool(34);
    record.missing = stmt.columnBool(35);
    record.thumb = stmt.columnText(36);
    record.subtitles = splitSubtitles(stmt.columnText(37));
    record.audioTrack = stmt.columnInt(38);
    record.subtitleTrack = stmt.columnInt(39);
    record.playbackRate = stmt.columnDouble(40);
    record.volume = stmt.columnDouble(41);
    record.subtitleDelay = stmt.columnDouble(42);
    return record;
}

std::vector<MediaRecord> Repository::query(const std::string& sql) {
    std::vector<MediaRecord> out;
    std::string error;
    auto stmt = db_.prepare(sql, &error);
    if (!stmt.valid()) {
        logError("db", "query failed: " + error);
        return out;
    }
    while (stmt.step()) out.push_back(readRow(stmt));
    return out;
}

int64_t Repository::upsert(const MediaRecord& record, std::string* error) {
    auto existing = findByPath(record.path);
    if (existing) {
        MediaRecord merged = record;
        merged.id = existing->id;
        merged.addedAt = existing->addedAt > 0 ? existing->addedAt : record.addedAt;
        merged.lastPlayed = record.lastPlayed > 0 ? record.lastPlayed : existing->lastPlayed;
        merged.playCount = std::max(record.playCount, existing->playCount);
        merged.position = record.position > 0.0 ? record.position : existing->position;
        merged.finished = record.finished || existing->finished;
        merged.favorite = record.favorite || existing->favorite;
        merged.thumb = record.thumb.empty() ? existing->thumb : record.thumb;
        merged.audioTrack = record.audioTrack >= 0 ? record.audioTrack : existing->audioTrack;
        merged.subtitleTrack = record.subtitleTrack >= 0 ? record.subtitleTrack : existing->subtitleTrack;
        merged.subtitleDelay = record.subtitleDelay != 0.0 ? record.subtitleDelay : existing->subtitleDelay;
        merged.volume = record.volume >= 0.0 ? record.volume : existing->volume;
        merged.playbackRate = record.playbackRate != 1.0 ? record.playbackRate : existing->playbackRate;
        if (!update(merged)) {
            if (error) *error = db_.lastError();
            return 0;
        }
        return merged.id;
    }

    const std::string sql =
        "INSERT INTO media (path,folder,rel_path,name,kind,title,normalized_title,year,season,episode,"
        "episode_end,quality,source,video_codec,audio_codec,edition,release_group,container,size,mtime,"
        "duration,width,height,fps,bitrate,audio_channels,bit_depth,hdr,added_at,last_played,play_count,"
        "position,finished,favorite,missing,thumb,subtitles,audio_track,subtitle_track,playback_rate,"
        "volume,subtitle_delay) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
    std::string localError;
    auto stmt = db_.prepare(sql, &localError);
    if (!stmt.valid()) {
        if (error) *error = localError;
        return 0;
    }
    int i = 1;
    stmt.bind(i++, record.path);
    stmt.bind(i++, record.folder);
    stmt.bind(i++, record.relPath);
    stmt.bind(i++, record.name);
    stmt.bind(i++, mediaKindToString(record.kind));
    stmt.bind(i++, record.title);
    stmt.bind(i++, record.normalizedTitle);
    stmt.bind(i++, record.year);
    stmt.bind(i++, record.season);
    stmt.bind(i++, record.episode);
    stmt.bind(i++, record.episodeEnd);
    stmt.bind(i++, record.quality);
    stmt.bind(i++, record.source);
    stmt.bind(i++, record.videoCodec);
    stmt.bind(i++, record.audioCodec);
    stmt.bind(i++, record.edition);
    stmt.bind(i++, record.releaseGroup);
    stmt.bind(i++, record.container);
    stmt.bind(i++, record.size);
    stmt.bind(i++, record.mtime);
    stmt.bind(i++, record.duration);
    stmt.bind(i++, record.width);
    stmt.bind(i++, record.height);
    stmt.bind(i++, record.fps);
    stmt.bind(i++, record.bitrate);
    stmt.bind(i++, record.audioChannels);
    stmt.bind(i++, record.bitDepth);
    stmt.bind(i++, record.hdr);
    stmt.bind(i++, record.addedAt > 0 ? record.addedAt : timeutil::nowUnix());
    stmt.bind(i++, record.lastPlayed);
    stmt.bind(i++, record.playCount);
    stmt.bind(i++, record.position);
    stmt.bind(i++, record.finished);
    stmt.bind(i++, record.favorite);
    stmt.bind(i++, record.missing);
    stmt.bind(i++, record.thumb);
    stmt.bind(i++, joinSubtitles(record.subtitles));
    stmt.bind(i++, record.audioTrack);
    stmt.bind(i++, record.subtitleTrack);
    stmt.bind(i++, record.playbackRate);
    stmt.bind(i++, record.volume);
    stmt.bind(i, record.subtitleDelay);
    if (!stmt.step()) {
        // INSERT has no row; a successful execution still reports false.
    }
    if (error) *error = db_.lastError();
    return db_.lastInsertRowId();
}

bool Repository::update(const MediaRecord& record) {
    const std::string sql =
        "UPDATE media SET folder=?,rel_path=?,name=?,kind=?,title=?,normalized_title=?,year=?,season=?,"
        "episode=?,episode_end=?,quality=?,source=?,video_codec=?,audio_codec=?,edition=?,release_group=?,"
        "container=?,size=?,mtime=?,duration=?,width=?,height=?,fps=?,bitrate=?,audio_channels=?,bit_depth=?,"
        "hdr=?,added_at=?,last_played=?,play_count=?,position=?,finished=?,favorite=?,missing=?,thumb=?,"
        "subtitles=?,audio_track=?,subtitle_track=?,playback_rate=?,volume=?,subtitle_delay=? WHERE id=?";
    std::string error;
    auto stmt = db_.prepare(sql, &error);
    if (!stmt.valid()) {
        logError("db", "update failed: " + error);
        return false;
    }
    int i = 1;
    stmt.bind(i++, record.folder);
    stmt.bind(i++, record.relPath);
    stmt.bind(i++, record.name);
    stmt.bind(i++, mediaKindToString(record.kind));
    stmt.bind(i++, record.title);
    stmt.bind(i++, record.normalizedTitle);
    stmt.bind(i++, record.year);
    stmt.bind(i++, record.season);
    stmt.bind(i++, record.episode);
    stmt.bind(i++, record.episodeEnd);
    stmt.bind(i++, record.quality);
    stmt.bind(i++, record.source);
    stmt.bind(i++, record.videoCodec);
    stmt.bind(i++, record.audioCodec);
    stmt.bind(i++, record.edition);
    stmt.bind(i++, record.releaseGroup);
    stmt.bind(i++, record.container);
    stmt.bind(i++, record.size);
    stmt.bind(i++, record.mtime);
    stmt.bind(i++, record.duration);
    stmt.bind(i++, record.width);
    stmt.bind(i++, record.height);
    stmt.bind(i++, record.fps);
    stmt.bind(i++, record.bitrate);
    stmt.bind(i++, record.audioChannels);
    stmt.bind(i++, record.bitDepth);
    stmt.bind(i++, record.hdr);
    stmt.bind(i++, record.addedAt);
    stmt.bind(i++, record.lastPlayed);
    stmt.bind(i++, record.playCount);
    stmt.bind(i++, record.position);
    stmt.bind(i++, record.finished);
    stmt.bind(i++, record.favorite);
    stmt.bind(i++, record.missing);
    stmt.bind(i++, record.thumb);
    stmt.bind(i++, joinSubtitles(record.subtitles));
    stmt.bind(i++, record.audioTrack);
    stmt.bind(i++, record.subtitleTrack);
    stmt.bind(i++, record.playbackRate);
    stmt.bind(i++, record.volume);
    stmt.bind(i++, record.subtitleDelay);
    stmt.bind(i, record.id);
    stmt.step();
    return true;
}

std::optional<MediaRecord> Repository::findById(int64_t id) {
    auto rows = query(std::string(kSelect) + " WHERE id=" + std::to_string(id) + " LIMIT 1");
    if (rows.empty()) return std::nullopt;
    return rows.front();
}

std::optional<MediaRecord> Repository::findByPath(const std::string& path) {
    std::string error;
    auto stmt = db_.prepare(std::string(kSelect) + " WHERE path=? LIMIT 1", &error);
    if (!stmt.valid()) return std::nullopt;
    stmt.bind(1, path);
    if (!stmt.step()) return std::nullopt;
    return readRow(stmt);
}

std::vector<MediaRecord> Repository::list(const LibraryFilter& filter) {
    std::string sql = kSelect;
    std::vector<std::string> clauses;
    if (!filter.query.empty()) {
        std::string escaped;
        for (const char c : filter.query) {
            if (c == '\'') escaped += "''";
            else escaped.push_back(c);
        }
        clauses.push_back("(name LIKE '%" + escaped + "%' OR title LIKE '%" + escaped +
                          "%' OR rel_path LIKE '%" + escaped + "%')");
    }
    if (filter.kind != MediaKind::Unknown) {
        clauses.push_back("kind='" + mediaKindToString(filter.kind) + "'");
    }
    if (filter.favoritesOnly) clauses.push_back("favorite=1");
    if (filter.unplayedOnly) clauses.push_back("play_count=0");
    if (filter.episodesOnly) clauses.push_back("season>0 AND episode>0");
    if (filter.moviesOnly) clauses.push_back("season=0");
    if (!clauses.empty()) {
        sql += " WHERE ";
        for (size_t i = 0; i < clauses.size(); ++i) {
            if (i) sql += " AND ";
            sql += clauses[i];
        }
    }
    const std::string direction = filter.descending ? " DESC" : " ASC";
    if (filter.sortBy == "name") sql += " ORDER BY name COLLATE NOCASE" + direction;
    else if (filter.sortBy == "duration") sql += " ORDER BY duration" + direction;
    else if (filter.sortBy == "size") sql += " ORDER BY size" + direction;
    else if (filter.sortBy == "lastPlayed") sql += " ORDER BY last_played" + direction;
    else if (filter.sortBy == "progress") sql += " ORDER BY (CASE WHEN duration>0 THEN position/duration ELSE 0 END)" + direction;
    else sql += " ORDER BY added_at" + direction;
    if (filter.limit > 0) sql += " LIMIT " + std::to_string(filter.limit);
    if (filter.offset > 0) sql += " OFFSET " + std::to_string(filter.offset);
    return query(sql);
}

std::vector<MediaRecord> Repository::continueWatching(int limit) {
    return query(std::string(kSelect) +
                 " WHERE position>5 AND duration>0 AND finished=0 AND missing=0 ORDER BY last_played DESC LIMIT " +
                 std::to_string(limit));
}

std::vector<MediaRecord> Repository::recentlyPlayed(int limit) {
    return query(std::string(kSelect) + " WHERE last_played>0 AND missing=0 ORDER BY last_played DESC LIMIT " +
                 std::to_string(limit));
}

std::vector<MediaRecord> Repository::favorites(int limit) {
    return query(std::string(kSelect) + " WHERE favorite=1 AND missing=0 ORDER BY added_at DESC LIMIT " +
                 std::to_string(limit));
}

std::vector<MediaRecord> Repository::episodesOf(const std::string& seriesKey, int season) {
    std::string escaped;
    for (const char c : seriesKey) {
        if (c == '\'') escaped += "''";
        else escaped.push_back(c);
    }
    return query(std::string(kSelect) + " WHERE normalized_title='" + escaped + "' AND season=" +
                 std::to_string(season) + " ORDER BY episode ASC");
}

int64_t Repository::count() {
    std::string error;
    auto stmt = db_.prepare("SELECT COUNT(*) FROM media", &error);
    return stmt.valid() && stmt.step() ? stmt.columnInt64(0) : 0;
}

double Repository::totalDuration() {
    std::string error;
    auto stmt = db_.prepare("SELECT COALESCE(SUM(duration),0) FROM media", &error);
    return stmt.valid() && stmt.step() ? stmt.columnDouble(0) : 0.0;
}

bool Repository::remove(int64_t id) {
    std::string error;
    auto stmt = db_.prepare("DELETE FROM media WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, id);
    stmt.step();
    auto cleanup = db_.prepare("DELETE FROM playlist_items WHERE media_id=?", &error);
    if (cleanup.valid()) {
        cleanup.bind(1, id);
        cleanup.step();
    }
    return true;
}

bool Repository::removeMissing() {
    std::string error;
    return db_.exec("DELETE FROM media WHERE missing=1", error);
}

bool Repository::markMissing(int64_t id, bool missing) {
    std::string error;
    auto stmt = db_.prepare("UPDATE media SET missing=? WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, missing);
    stmt.bind(2, id);
    stmt.step();
    return true;
}

bool Repository::updateProgress(int64_t id, double position, double duration, int64_t when) {
    std::string error;
    auto stmt = db_.prepare(
        "UPDATE media SET position=?, duration=CASE WHEN ?>0 THEN ? ELSE duration END, last_played=?, "
        "play_count=play_count+1, finished=CASE WHEN ?>0 AND ?>0.95*? THEN 1 ELSE finished END WHERE id=?",
        &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, position);
    stmt.bind(2, duration);
    stmt.bind(3, duration);
    stmt.bind(4, when > 0 ? when : timeutil::nowUnix());
    stmt.bind(5, duration);
    stmt.bind(6, position);
    stmt.bind(7, duration);
    stmt.bind(8, id);
    stmt.step();
    return true;
}

bool Repository::setFavorite(int64_t id, bool favorite) {
    std::string error;
    auto stmt = db_.prepare("UPDATE media SET favorite=? WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, favorite);
    stmt.bind(2, id);
    stmt.step();
    return true;
}

bool Repository::setThumbnail(int64_t id, const std::string& path) {
    std::string error;
    auto stmt = db_.prepare("UPDATE media SET thumb=? WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, path);
    stmt.bind(2, id);
    stmt.step();
    return true;
}

bool Repository::setTrackSelection(int64_t id, int audioTrack, int subtitleTrack) {
    std::string error;
    auto stmt = db_.prepare("UPDATE media SET audio_track=?, subtitle_track=? WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, audioTrack);
    stmt.bind(2, subtitleTrack);
    stmt.bind(3, id);
    stmt.step();
    return true;
}

bool Repository::setPlaybackSettings(int64_t id, double rate, double volume, double subtitleDelay) {
    std::string error;
    auto stmt = db_.prepare("UPDATE media SET playback_rate=?, volume=?, subtitle_delay=? WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, rate);
    stmt.bind(2, volume);
    stmt.bind(3, subtitleDelay);
    stmt.bind(4, id);
    stmt.step();
    return true;
}

bool Repository::setFileSettings(int64_t id, const std::string& json) {
    std::string error;
    auto stmt = db_.prepare("INSERT INTO file_settings(media_id,json) VALUES(?,?) "
                            "ON CONFLICT(media_id) DO UPDATE SET json=excluded.json",
                            &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, id);
    stmt.bind(2, json);
    stmt.step();
    return true;
}

int64_t Repository::addBookmark(int64_t mediaId, const std::string& path, double positionSec, const std::string& note,
                                const std::string& thumbPath) {
    std::string error;
    auto stmt = db_.prepare("INSERT INTO bookmarks(media_id,path,position,note,thumb,created_at) VALUES(?,?,?,?,?,?)",
                            &error);
    if (!stmt.valid()) return 0;
    stmt.bind(1, mediaId);
    stmt.bind(2, path);
    stmt.bind(3, positionSec);
    stmt.bind(4, note);
    stmt.bind(5, thumbPath);
    stmt.bind(6, static_cast<int64_t>(std::time(nullptr)));
    if (!stmt.step()) return 0;
    return db_.lastInsertRowId();
}

bool Repository::removeBookmark(int64_t id) {
    std::string error;
    auto stmt = db_.prepare("DELETE FROM bookmarks WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, id);
    return stmt.step();
}

std::vector<Bookmark> Repository::bookmarks(int64_t mediaId) {
    std::vector<Bookmark> items;
    std::string error;
    auto stmt = db_.prepare("SELECT id,media_id,path,position,note,thumb,created_at FROM bookmarks "
                            "WHERE media_id=? ORDER BY position",
                            &error);
    if (!stmt.valid()) return items;
    stmt.bind(1, mediaId);
    while (stmt.step()) {
        Bookmark bookmark;
        bookmark.id = stmt.columnInt64(0);
        bookmark.mediaId = stmt.columnInt64(1);
        bookmark.path = stmt.columnText(2);
        bookmark.positionSec = stmt.columnDouble(3);
        bookmark.note = stmt.columnText(4);
        bookmark.thumbPath = stmt.columnText(5);
        bookmark.createdAt = stmt.columnInt64(6);
        items.push_back(std::move(bookmark));
    }
    return items;
}

std::string Repository::fileSettings(int64_t id) {
    std::string error;
    auto stmt = db_.prepare("SELECT json FROM file_settings WHERE media_id=?", &error);
    if (!stmt.valid()) return "{}";
    stmt.bind(1, id);
    if (!stmt.step()) return "{}";
    return stmt.columnText(0);
}

int64_t Repository::addFolder(const std::string& path, bool recursive, std::string* error) {
    std::string localError;
    auto stmt = db_.prepare("INSERT INTO folders(path,added_at,recursive) VALUES(?,?,?) "
                            "ON CONFLICT(path) DO UPDATE SET recursive=excluded.recursive",
                            &localError);
    if (!stmt.valid()) {
        if (error) *error = localError;
        return 0;
    }
    stmt.bind(1, path);
    stmt.bind(2, timeutil::nowUnix());
    stmt.bind(3, recursive);
    stmt.step();
    auto found = db_.prepare("SELECT id FROM folders WHERE path=?", &localError);
    if (found.valid()) {
        found.bind(1, path);
        if (found.step()) return found.columnInt64(0);
    }
    return 0;
}

std::vector<FolderRecord> Repository::folders() {
    std::vector<FolderRecord> out;
    std::string error;
    auto stmt = db_.prepare(
        "SELECT f.id,f.path,f.added_at,f.last_scan,f.recursive,"
        "(SELECT COUNT(*) FROM media m WHERE m.folder=f.path) FROM folders f ORDER BY f.path",
        &error);
    if (!stmt.valid()) return out;
    while (stmt.step()) {
        FolderRecord folder;
        folder.id = stmt.columnInt64(0);
        folder.path = stmt.columnText(1);
        folder.addedAt = stmt.columnInt64(2);
        folder.lastScan = stmt.columnInt64(3);
        folder.recursive = stmt.columnBool(4);
        folder.itemCount = stmt.columnInt(5);
        out.push_back(std::move(folder));
    }
    return out;
}

bool Repository::removeFolder(int64_t id) {
    std::string error;
    auto stmt = db_.prepare("DELETE FROM folders WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, id);
    stmt.step();
    return true;
}

bool Repository::touchFolder(int64_t id, int64_t when) {
    std::string error;
    auto stmt = db_.prepare("UPDATE folders SET last_scan=? WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, when);
    stmt.bind(2, id);
    stmt.step();
    return true;
}

int64_t Repository::createPlaylist(const std::string& name, std::string* error) {
    std::string localError;
    auto stmt = db_.prepare("INSERT INTO playlists(name,created_at) VALUES(?,?)", &localError);
    if (!stmt.valid()) {
        if (error) *error = localError;
        return 0;
    }
    stmt.bind(1, name);
    stmt.bind(2, timeutil::nowUnix());
    stmt.step();
    return db_.lastInsertRowId();
}

bool Repository::renamePlaylist(int64_t id, const std::string& name) {
    std::string error;
    auto stmt = db_.prepare("UPDATE playlists SET name=? WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, name);
    stmt.bind(2, id);
    stmt.step();
    return true;
}

bool Repository::deletePlaylist(int64_t id) {
    std::string error;
    auto stmt = db_.prepare("DELETE FROM playlists WHERE id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, id);
    stmt.step();
    auto items = db_.prepare("DELETE FROM playlist_items WHERE playlist_id=?", &error);
    if (items.valid()) {
        items.bind(1, id);
        items.step();
    }
    return true;
}

std::vector<PlaylistRecord> Repository::playlists() {
    std::vector<PlaylistRecord> out;
    std::string error;
    auto stmt = db_.prepare("SELECT id,name,created_at FROM playlists ORDER BY name COLLATE NOCASE", &error);
    if (!stmt.valid()) return out;
    while (stmt.step()) {
        PlaylistRecord playlist;
        playlist.id = stmt.columnInt64(0);
        playlist.name = stmt.columnText(1);
        playlist.createdAt = stmt.columnInt64(2);
        auto items = db_.prepare("SELECT media_id FROM playlist_items WHERE playlist_id=? ORDER BY position", &error);
        if (items.valid()) {
            items.bind(1, playlist.id);
            while (items.step()) playlist.items.push_back(items.columnInt64(0));
        }
        out.push_back(std::move(playlist));
    }
    return out;
}

bool Repository::addToPlaylist(int64_t playlistId, int64_t mediaId) {
    std::string error;
    auto stmt = db_.prepare(
        "INSERT OR IGNORE INTO playlist_items(playlist_id,media_id,position) "
        "VALUES(?,?,(SELECT COALESCE(MAX(position),0)+1 FROM playlist_items WHERE playlist_id=?))",
        &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, playlistId);
    stmt.bind(2, mediaId);
    stmt.bind(3, playlistId);
    stmt.step();
    return true;
}

bool Repository::removeFromPlaylist(int64_t playlistId, int64_t mediaId) {
    std::string error;
    auto stmt = db_.prepare("DELETE FROM playlist_items WHERE playlist_id=? AND media_id=?", &error);
    if (!stmt.valid()) return false;
    stmt.bind(1, playlistId);
    stmt.bind(2, mediaId);
    stmt.step();
    return true;
}

std::vector<MediaRecord> Repository::playlistItems(int64_t playlistId) {
    return query(std::string(kSelect) +
                 " WHERE id IN (SELECT media_id FROM playlist_items WHERE playlist_id=" +
                 std::to_string(playlistId) + ") ORDER BY (SELECT position FROM playlist_items pi WHERE pi.media_id=media.id)");
}

int64_t Repository::addHistory(int64_t mediaId, double position, double duration) {
    std::string error;
    auto stmt = db_.prepare(
        "INSERT INTO watch_history(media_id,started_at,ended_at,position,duration) VALUES(?,?,?,?,?)", &error);
    if (!stmt.valid()) return 0;
    const int64_t now = timeutil::nowUnix();
    stmt.bind(1, mediaId);
    stmt.bind(2, now);
    stmt.bind(3, now);
    stmt.bind(4, position);
    stmt.bind(5, duration);
    stmt.step();
    return db_.lastInsertRowId();
}

std::vector<HistoryEntry> Repository::history(int limit) {
    std::vector<HistoryEntry> out;
    std::string error;
    auto stmt = db_.prepare(
        "SELECT h.id,h.media_id,COALESCE(m.title,m.name),h.started_at,h.ended_at,h.position,h.duration "
        "FROM watch_history h LEFT JOIN media m ON m.id=h.media_id ORDER BY h.started_at DESC LIMIT ?",
        &error);
    if (!stmt.valid()) return out;
    stmt.bind(1, limit);
    while (stmt.step()) {
        HistoryEntry entry;
        entry.id = stmt.columnInt64(0);
        entry.mediaId = stmt.columnInt64(1);
        entry.title = stmt.columnText(2);
        entry.startedAt = stmt.columnInt64(3);
        entry.endedAt = stmt.columnInt64(4);
        entry.position = stmt.columnDouble(5);
        entry.duration = stmt.columnDouble(6);
        out.push_back(std::move(entry));
    }
    return out;
}

bool Repository::clearHistory() {
    std::string error;
    return db_.exec("DELETE FROM watch_history", error);
}

bool Repository::clearLibrary() {
    std::string error;
    return db_.exec("DELETE FROM media; DELETE FROM playlist_items; DELETE FROM file_settings;", error);
}

}  // namespace mss::library
