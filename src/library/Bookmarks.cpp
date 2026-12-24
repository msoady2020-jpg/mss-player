#include "mss/library/Bookmarks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mss::library {

void BookmarkList::set(std::vector<Bookmark> items) {
    items_ = std::move(items);
    sortByPosition();
}

void BookmarkList::add(Bookmark bookmark) {
    items_.push_back(std::move(bookmark));
    sortByPosition();
}

bool BookmarkList::remove(int64_t id) {
    const auto before = items_.size();
    items_.erase(std::remove_if(items_.begin(), items_.end(), [id](const Bookmark& item) { return item.id == id; }),
                 items_.end());
    return items_.size() != before;
}

const Bookmark* BookmarkList::nearest(double positionSec, double toleranceSec) const {
    const Bookmark* best = nullptr;
    double bestDistance = toleranceSec;
    for (const auto& item : items_) {
        const double distance = std::fabs(item.positionSec - positionSec);
        if (distance <= bestDistance) {
            bestDistance = distance;
            best = &item;
        }
    }
    return best;
}

void BookmarkList::sortByPosition() {
    std::sort(items_.begin(), items_.end(), [](const Bookmark& a, const Bookmark& b) {
        if (a.positionSec != b.positionSec) return a.positionSec < b.positionSec;
        return a.id < b.id;
    });
}

std::string exportBookmarks(const std::vector<Bookmark>& bookmarks, const std::string& fileLabel) {
    std::string text = "MSS Cinema Vault\n";
    text += "file: " + fileLabel + "\n";
    text += "marks: " + std::to_string(bookmarks.size()) + "\n\n";
    for (const auto& bookmark : bookmarks) {
        const int total = static_cast<int>(std::lround(bookmark.positionSec));
        char stamp[32];
        std::snprintf(stamp, sizeof stamp, "%02d:%02d:%02d", total / 3600, (total % 3600) / 60, total % 60);
        text += std::string(stamp) + "  " + bookmark.note;
        if (!bookmark.thumbPath.empty()) text += "  [" + bookmark.thumbPath + "]";
        text += "\n";
    }
    return text;
}

}  // namespace mss::library
