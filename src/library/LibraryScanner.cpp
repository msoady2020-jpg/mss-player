#include "mss/library/LibraryScanner.h"

#include <chrono>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"
#include "mss/core/Str.h"
#include "mss/core/Time.h"
#include "mss/library/Organizer.h"

namespace mss::library {

MediaRecord LibraryScanner::recordFromPath(const std::string& path) {
    const ParsedName parsed = parseFileName(path);
    MediaRecord record;
    record.path = fs::absolute(path);
    record.folder = fs::parentDir(record.path);
    record.relPath = fs::fileName(path);
    record.name = fs::fileName(path);
    record.kind = parsed.kind == MediaKind::Unknown ? fs::kindOf(path) : parsed.kind;
    record.title = parsed.title;
    record.normalizedTitle = parsed.normalizedTitle;
    record.year = parsed.year;
    record.season = parsed.season;
    record.episode = parsed.episode;
    record.episodeEnd = parsed.episodeEnd;
    record.quality = parsed.quality;
    record.source = parsed.source;
    record.videoCodec = parsed.videoCodec;
    record.audioCodec = parsed.audioCodec;
    record.edition = parsed.edition;
    record.releaseGroup = parsed.releaseGroup;
    record.size = fs::fileSize(path);
    record.mtime = fs::modifiedTime(path);
    record.addedAt = timeutil::nowUnix();
    record.subtitles = fs::findSidecarSubtitles(path);
    return record;
}

bool LibraryScanner::probeAndUpsert(const std::string& path, bool force, std::string* error) {
    MediaRecord record = recordFromPath(path);
    const auto existing = repository_.findByPath(record.path);
    if (existing && !force && existing->mtime == record.mtime && existing->duration > 0.0) {
        return false;  // unchanged
    }
    if (existing) {
        record.id = existing->id;
        record.addedAt = existing->addedAt;
        record.lastPlayed = existing->lastPlayed;
        record.playCount = existing->playCount;
        record.position = existing->position;
        record.finished = existing->finished;
        record.favorite = existing->favorite;
        record.thumb = existing->thumb;
        record.audioTrack = existing->audioTrack;
        record.subtitleTrack = existing->subtitleTrack;
        record.playbackRate = existing->playbackRate;
        record.volume = existing->volume;
        record.subtitleDelay = existing->subtitleDelay;
    }

    const media::ProbeResult probe = probe_.probe(path);
    if (probe.ok) {
        record.duration = probe.info.durationSec;
        record.width = probe.info.width;
        record.height = probe.info.height;
        record.fps = probe.info.fps;
        record.bitrate = probe.info.bitrate;
        record.audioChannels = probe.info.audioChannels;
        record.bitDepth = probe.info.bitDepth;
        record.hdr = probe.info.hdr10 || probe.info.hlg || probe.info.dolbyVision;
        record.container = probe.info.container;
        if (!probe.info.videoCodec.empty()) record.videoCodec = probe.info.videoCodec;
        if (!probe.info.audioCodec.empty()) record.audioCodec = probe.info.audioCodec;
        if (record.size <= 0) record.size = probe.info.sizeBytes;
        if (record.title.empty()) record.title = probe.info.title;
    } else if (error) {
        *error = probe.error;
    }

    const int64_t id = repository_.upsert(record, error);
    return id > 0;
}

ScanSummary LibraryScanner::scanFolder(const std::string& root, bool recursive,
                                       const std::function<void(const ScanProgress&)>& progress) {
    ScanSummary summary;
    const auto start = std::chrono::steady_clock::now();

    fs::ScanOptions options;
    options.recursive = recursive;
    const auto files = fs::scanFolder(root, options);
    summary.found = files.size();

    ScanProgress state;
    for (const auto& file : files) {
        state.scanned++;
        state.currentFile = file.path;
        const auto existing = repository_.findByPath(file.path);
        std::string error;
        const bool changed = probeAndUpsert(file.path, false, &error);
        if (changed) {
            if (existing) {
                ++summary.updated;
                ++state.updated;
            } else {
                ++summary.added;
                ++state.added;
            }
        } else if (!error.empty()) {
            ++summary.failed;
            ++state.failed;
            if (summary.errors.size() < 20) summary.errors.push_back(error);
        }
        if (progress) progress(state);
    }

    repository_.addFolder(root, recursive);
    summary.elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    logInfo("library", "scan " + root + ": " + std::to_string(summary.found) + " found, " +
                           std::to_string(summary.added) + " added, " + std::to_string(summary.updated) +
                           " updated");
    return summary;
}

ScanSummary LibraryScanner::scanAll() {
    ScanSummary total;
    for (const auto& folder : repository_.folders()) {
        const ScanSummary summary = scanFolder(folder.path, folder.recursive);
        total.found += summary.found;
        total.added += summary.added;
        total.updated += summary.updated;
        total.failed += summary.failed;
        total.elapsedMs += summary.elapsedMs;
        for (const auto& error : summary.errors) {
            if (total.errors.size() < 20) total.errors.push_back(error);
        }
        repository_.touchFolder(folder.id, timeutil::nowUnix());
    }
    total.removed = static_cast<size_t>(pruneMissing());
    return total;
}

int LibraryScanner::pruneMissing() {
    int marked = 0;
    const auto all = repository_.list();
    for (const auto& record : all) {
        const bool present = fs::isRegularFile(record.path);
        if (!present && !record.missing) {
            repository_.markMissing(record.id, true);
            ++marked;
        } else if (present && record.missing) {
            repository_.markMissing(record.id, false);
        }
    }
    return marked;
}

}  // namespace mss::library
