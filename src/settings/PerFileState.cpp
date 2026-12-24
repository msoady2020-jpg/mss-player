#include "mss/settings/PerFileState.h"

#include <algorithm>

namespace mss {

void PerFileStore::set(const std::string& path, const FilePlaybackState& state, std::size_t maxEntries) {
    if (path.empty()) return;
    if (state.empty()) {
        entries_.erase(path);
        order_.erase(std::remove(order_.begin(), order_.end(), path), order_.end());
        return;
    }
    const bool known = entries_.find(path) != entries_.end();
    entries_[path] = state;
    if (!known) order_.push_back(path);

    if (maxEntries == 0) maxEntries = 1;
    while (order_.size() > maxEntries) {
        const std::string oldest = order_.front();
        order_.erase(order_.begin());
        entries_.erase(oldest);
    }
}

std::optional<FilePlaybackState> PerFileStore::get(const std::string& path) const {
    const auto it = entries_.find(path);
    if (it == entries_.end()) return std::nullopt;
    return it->second;
}

void PerFileStore::load(const std::map<std::string, FilePlaybackState>& entries) {
    entries_.clear();
    order_.clear();
    for (const auto& [path, state] : entries) {
        if (state.empty()) continue;
        entries_[path] = state;
        order_.push_back(path);
    }
}

void PerFileStore::clear() {
    entries_.clear();
    order_.clear();
}

}  // namespace mss
