#pragma once

#include <functional>
#include <string>
#include <vector>

#include "mss/library/Repository.h"
#include "mss/media/MediaProbe.h"

namespace mss::library {

struct ScanProgress {
    size_t scanned = 0;
    size_t added = 0;
    size_t updated = 0;
    size_t failed = 0;
    std::string currentFile;
};

struct ScanSummary {
    size_t found = 0;
    size_t added = 0;
    size_t updated = 0;
    size_t removed = 0;
    size_t failed = 0;
    int64_t elapsedMs = 0;
    std::vector<std::string> errors;
};

// Glues the organizer, the probe and the repository together: walks folders,
// derives metadata from names, probes the real streams and stores the result.
class LibraryScanner {
public:
    LibraryScanner(Repository& repository, media::MediaProbe& probe) : repository_(repository), probe_(probe) {}

    ScanSummary scanFolder(const std::string& root, bool recursive,
                           const std::function<void(const ScanProgress&)>& progress = {});
    ScanSummary scanAll();

    bool probeAndUpsert(const std::string& path, bool force = false, std::string* error = nullptr);

    // Builds a repository record from the file name alone (no probing).
    static MediaRecord recordFromPath(const std::string& path);

    // Marks records whose files disappeared. Returns how many were marked.
    int pruneMissing();

private:
    Repository& repository_;
    media::MediaProbe& probe_;
};

}  // namespace mss::library
