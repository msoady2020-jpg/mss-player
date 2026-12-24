#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mss::library {

// A marked moment in a file, with a note and a thumbnail of that frame.
struct Bookmark {
    int64_t id = 0;
    int64_t mediaId = 0;
    std::string path;
    double positionSec = 0.0;
    std::string note;
    std::string thumbPath;
    int64_t createdAt = 0;
};

// The in-memory view of one file's bookmarks: the repository owns storage, this
// class owns ordering and lookup so the logic is testable.
class BookmarkList {
public:
    void set(std::vector<Bookmark> items);
    void add(Bookmark bookmark);
    bool remove(int64_t id);
    [[nodiscard]] const std::vector<Bookmark>& items() const { return items_; }
    [[nodiscard]] std::size_t size() const { return items_.size(); }
    [[nodiscard]] const Bookmark* nearest(double positionSec, double toleranceSec) const;
    void sortByPosition();

private:
    std::vector<Bookmark> items_;
};

// Export bundle: a readable file the user can keep or send.
std::string exportBookmarks(const std::vector<Bookmark>& bookmarks, const std::string& fileLabel);

}  // namespace mss::library
