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

namespace mss {

void SeriesAudioPrefs::set(const std::string& seriesKey, const std::string& language) {
    if (seriesKey.empty()) return;
    if (language.empty()) {
        entries_.erase(seriesKey);
        return;
    }
    entries_[seriesKey] = language;
}

std::optional<std::string> SeriesAudioPrefs::get(const std::string& seriesKey) const {
    const auto it = entries_.find(seriesKey);
    if (it == entries_.end()) return std::nullopt;
    return it->second;
}

void SeriesAudioPrefs::load(const std::map<std::string, std::string>& entries) {
    entries_.clear();
    for (const auto& [key, language] : entries) {
        if (!key.empty() && !language.empty()) entries_[key] = language;
    }
}

void SeriesAudioPrefs::clear() { entries_.clear(); }

std::string SeriesAudioPrefs::seriesKeyFor(const std::string& path, const std::string& showTitle) {
    if (!showTitle.empty()) return showTitle;
    const auto slash = path.find_last_of("/\\");
    if (slash == std::string::npos) return {};
    const std::string parent = path.substr(0, slash);
    const auto parentSlash = parent.find_last_of("/\\");
    if (parentSlash == std::string::npos) return parent;
    return parent.substr(parentSlash + 1);
}

}  // namespace mss
