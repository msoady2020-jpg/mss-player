#include <string>

#include "mss/library/Bookmarks.h"
#include "test_framework.h"

using namespace mss::library;

namespace {
Bookmark make(int64_t id, double position, const std::string& note) {
    Bookmark bookmark;
    bookmark.id = id;
    bookmark.positionSec = position;
    bookmark.note = note;
    return bookmark;
}
}  // namespace

TEST(bookmarks_keep_position_order) {
    BookmarkList list;
    list.add(make(2, 120.0, "second"));
    list.add(make(1, 30.0, "first"));
    CHECK_EQ(static_cast<int>(list.size()), 2);
    CHECK_EQ(list.items()[0].note, std::string("first"));
    CHECK_EQ(list.items()[1].note, std::string("second"));
}

TEST(bookmarks_find_the_nearest_mark) {
    BookmarkList list;
    list.set({make(1, 30.0, "a"), make(2, 120.0, "b")});
    const auto* near = list.nearest(32.0, 5.0);
    CHECK(near != nullptr);
    CHECK(near && near->note == "a");
    CHECK(list.nearest(200.0, 5.0) == nullptr);
}

TEST(bookmarks_remove_by_id) {
    BookmarkList list;
    list.set({make(1, 30.0, "a"), make(2, 120.0, "b")});
    CHECK(list.remove(1));
    CHECK_EQ(static_cast<int>(list.size()), 1);
    CHECK(!list.remove(99));
}

TEST(bookmarks_export_is_readable) {
    Bookmark bookmark = make(1, 3671.0, "the reveal");
    bookmark.thumbPath = "C:/thumbs/1.png";
    const std::string text = exportBookmarks({bookmark}, "movie.mkv");
    CHECK(text.find("MSS Cinema Vault") != std::string::npos);
    CHECK(text.find("movie.mkv") != std::string::npos);
    CHECK(text.find("01:01:11") != std::string::npos);
    CHECK(text.find("the reveal") != std::string::npos);
}
