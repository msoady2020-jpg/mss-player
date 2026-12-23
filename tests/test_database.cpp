#include <filesystem>
#include <random>
#include <string>

#include "mss/core/Fs.h"
#include "mss/core/Time.h"
#include "mss/library/Repository.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::library;

namespace {

std::string makeTempDir(const std::string& tag) {
    static int counter = 0;
    static const unsigned seed = std::random_device{}();
    const std::string path = fs::tempDir() + "/mss_test_" + tag + "_" + std::to_string(seed) + "_" +
                             std::to_string(counter++);
    std::filesystem::remove_all(path);
    fs::ensureDirectory(path);
    return path;
}

MediaRecord sampleMedia(const std::string& name, double duration = 600.0) {
    MediaRecord record;
    record.path = "/media/" + name;
    record.folder = "/media";
    record.relPath = name;
    record.name = name;
    record.kind = MediaKind::Video;
    record.title = "Sample";
    record.normalizedTitle = "sample";
    record.duration = duration;
    record.size = 1024;
    record.width = 1920;
    record.height = 1080;
    record.addedAt = timeutil::nowUnix();
    return record;
}

}  // namespace

TEST(database_opens_and_migrates) {
    const std::string dir = makeTempDir("db");
    Repository repo;
    std::string error;
    CHECK(repo.open(dir + "/library.db", error));
    CHECK(error.empty());
    CHECK(repo.isOpen());
    CHECK_EQ(repo.database().userVersion(), 1);
    CHECK_EQ(repo.count(), static_cast<int64_t>(0));
    repo.close();
}

TEST(database_insert_and_find) {
    const std::string dir = makeTempDir("insert");
    Repository repo;
    std::string error;
    CHECK(repo.open(dir + "/library.db", error));

    const int64_t id = repo.upsert(sampleMedia("movie.mkv"), &error);
    CHECK(id > 0);
    CHECK(error.empty());

    auto found = repo.findById(id);
    CHECK(found.has_value());
    CHECK_EQ(found->name, std::string("movie.mkv"));
    CHECK_NEAR(found->duration, 600.0, 1e-6);
    CHECK_EQ(found->width, 1920);

    auto byPath = repo.findByPath("/media/movie.mkv");
    CHECK(byPath.has_value());
    CHECK_EQ(byPath->id, id);

    CHECK(!repo.findByPath("/media/missing.mkv").has_value());
    repo.close();
}

TEST(database_upsert_is_idempotent) {
    const std::string dir = makeTempDir("upsert");
    Repository repo;
    std::string error;
    CHECK(repo.open(dir + "/library.db", error));

    const int64_t first = repo.upsert(sampleMedia("movie.mkv"), &error);
    MediaRecord again = sampleMedia("movie.mkv", 900.0);
    const int64_t second = repo.upsert(again, &error);
    CHECK_EQ(first, second);
    CHECK_EQ(repo.count(), static_cast<int64_t>(1));
    auto found = repo.findById(first);
    CHECK_NEAR(found->duration, 900.0, 1e-6);
    repo.close();
}

TEST(database_progress_and_continue_watching) {
    const std::string dir = makeTempDir("progress");
    Repository repo;
    std::string error;
    CHECK(repo.open(dir + "/library.db", error));

    const int64_t id = repo.upsert(sampleMedia("ep1.mkv", 1800.0), &error);
    CHECK(id > 0);
    CHECK(repo.updateProgress(id, 300.0, 1800.0, timeutil::nowUnix()));
    const auto stored = repo.findById(id);
    CHECK(stored.has_value());
    CHECK_NEAR(stored->position, 300.0, 1e-6);
    CHECK(stored->lastPlayed > 0);

    auto resume = repo.continueWatching();
    CHECK_EQ(resume.size(), static_cast<size_t>(1));
    CHECK_NEAR(resume[0].position, 300.0, 1e-6);
    CHECK(resume[0].resumable());

    // Watching to the end marks it finished and removes it from resume.
    CHECK(repo.updateProgress(id, 1795.0, 1800.0, timeutil::nowUnix()));
    resume = repo.continueWatching();
    CHECK_EQ(resume.size(), static_cast<size_t>(0));

    auto recent = repo.recentlyPlayed();
    CHECK_EQ(recent.size(), static_cast<size_t>(1));
    CHECK(recent[0].playCount >= 2);
    repo.close();
}

TEST(database_favorites_and_filter) {
    const std::string dir = makeTempDir("filter");
    Repository repo;
    std::string error;
    CHECK(repo.open(dir + "/library.db", error));

    const int64_t a = repo.upsert(sampleMedia("Alpha.2020.mkv"), &error);
    repo.upsert(sampleMedia("Beta.S01E01.mkv"), &error);
    CHECK(repo.setFavorite(a, true));

    LibraryFilter favorites;
    favorites.favoritesOnly = true;
    CHECK_EQ(repo.list(favorites).size(), static_cast<size_t>(1));

    LibraryFilter search;
    search.query = "Beta";
    CHECK_EQ(repo.list(search).size(), static_cast<size_t>(1));

    LibraryFilter movies;
    movies.moviesOnly = true;
    CHECK_EQ(repo.list(movies).size(), static_cast<size_t>(2));
    repo.close();
}

TEST(database_playlists) {
    const std::string dir = makeTempDir("playlist");
    Repository repo;
    std::string error;
    CHECK(repo.open(dir + "/library.db", error));

    const int64_t mediaA = repo.upsert(sampleMedia("a.mkv"), &error);
    const int64_t mediaB = repo.upsert(sampleMedia("b.mkv"), &error);
    const int64_t playlist = repo.createPlaylist("Weekend", &error);
    CHECK(playlist > 0);
    CHECK(repo.addToPlaylist(playlist, mediaA));
    CHECK(repo.addToPlaylist(playlist, mediaB));
    CHECK(repo.addToPlaylist(playlist, mediaA));  // duplicate is ignored

    auto items = repo.playlistItems(playlist);
    CHECK_EQ(items.size(), static_cast<size_t>(2));

    auto all = repo.playlists();
    CHECK_EQ(all.size(), static_cast<size_t>(1));
    CHECK_EQ(all[0].name, std::string("Weekend"));
    CHECK_EQ(all[0].items.size(), static_cast<size_t>(2));

    CHECK(repo.removeFromPlaylist(playlist, mediaA));
    CHECK_EQ(repo.playlistItems(playlist).size(), static_cast<size_t>(1));
    CHECK(repo.deletePlaylist(playlist));
    CHECK_EQ(repo.playlists().size(), static_cast<size_t>(0));
    repo.close();
}

TEST(database_history_and_settings) {
    const std::string dir = makeTempDir("history");
    Repository repo;
    std::string error;
    CHECK(repo.open(dir + "/library.db", error));

    const int64_t id = repo.upsert(sampleMedia("movie.mkv"), &error);
    repo.addHistory(id, 120.0, 600.0);
    const auto entries = repo.history();
    CHECK_EQ(entries.size(), static_cast<size_t>(1));
    CHECK_EQ(entries[0].mediaId, id);
    CHECK_EQ(entries[0].title, std::string("Sample"));

    CHECK(repo.setFileSettings(id, R"({"brightness":5})"));
    CHECK_EQ(repo.fileSettings(id), std::string(R"({"brightness":5})"));
    CHECK_EQ(repo.fileSettings(id + 999), std::string("{}"));

    CHECK(repo.setTrackSelection(id, 2, 3));
    auto found = repo.findById(id);
    CHECK_EQ(found->audioTrack, 2);
    CHECK_EQ(found->subtitleTrack, 3);

    CHECK(repo.clearHistory());
    CHECK_EQ(repo.history().size(), static_cast<size_t>(0));
    repo.close();
}

TEST(database_folders) {
    const std::string dir = makeTempDir("folders");
    Repository repo;
    std::string error;
    CHECK(repo.open(dir + "/library.db", error));

    const int64_t folder = repo.addFolder("/media/movies", true, &error);
    CHECK(folder > 0);
    repo.upsert(sampleMedia("movie.mkv"), &error);
    auto folders = repo.folders();
    CHECK_EQ(folders.size(), static_cast<size_t>(1));
    CHECK_EQ(folders[0].path, std::string("/media/movies"));
    CHECK(repo.touchFolder(folder, timeutil::nowUnix()));
    CHECK(repo.removeFolder(folder));
    CHECK_EQ(repo.folders().size(), static_cast<size_t>(0));
    repo.close();
}

TEST(database_persists_across_reopen) {
    const std::string dir = makeTempDir("persist");
    const std::string dbPath = dir + "/library.db";
    {
        Repository repo;
        std::string error;
        CHECK(repo.open(dbPath, error));
        repo.upsert(sampleMedia("persisted.mkv"), &error);
        repo.close();
    }
    Repository reopened;
    std::string error;
    CHECK(reopened.open(dbPath, error));
    CHECK_EQ(reopened.count(), static_cast<int64_t>(1));
    reopened.close();
}
