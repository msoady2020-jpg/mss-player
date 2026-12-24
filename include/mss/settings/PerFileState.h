#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace mss {

// Volume and speed the user last used on one file. Stored in settings.json so
// the portable build keeps it next to the executable.
struct FilePlaybackState {
    double volume = 1.0;
    double speed = 1.0;
    bool hasVolume = false;
    bool hasSpeed = false;

    [[nodiscard]] bool empty() const { return !hasVolume && !hasSpeed; }
};

class PerFileStore {
public:
    // Oldest entry is dropped once the store is full, so settings.json stays small.
    void set(const std::string& path, const FilePlaybackState& state, std::size_t maxEntries = 400);
    [[nodiscard]] std::optional<FilePlaybackState> get(const std::string& path) const;
    [[nodiscard]] std::size_t size() const { return entries_.size(); }
    [[nodiscard]] const std::map<std::string, FilePlaybackState>& entries() const { return entries_; }
    void load(const std::map<std::string, FilePlaybackState>& entries);
    void clear();

private:
    std::map<std::string, FilePlaybackState> entries_;
    std::vector<std::string> order_;  // oldest first
};

}  // namespace mss
