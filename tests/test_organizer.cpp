#include <string>
#include <vector>

#include "mss/core/Fs.h"
#include "mss/core/Time.h"
#include "mss/library/Organizer.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::library;

TEST(organizer_reference_cases) {
    // The exact cases the previous native starter covered.
    CHECK_EQ(libraryLabel("Breaking.Bad.S01E02.720p"), std::string("[TV] Breaking Bad S01E02"));
    CHECK_EQ(libraryLabel("Friends 3x07"), std::string("[TV] Friends S03E07"));
    CHECK_EQ(libraryLabel("Dune.2021.2160p.HDR"), std::string("[Movie] Dune (2021)"));
    CHECK_EQ(libraryLabel("Blade Runner 2049 (2017)"), std::string("[Movie] Blade Runner 2049 (2017)"));
    CHECK_EQ(libraryLabel("holiday_clip"), std::string("[Video] holiday clip"));
    CHECK_EQ(libraryLabel("clip 1920x1080"), std::string("[Video] clip 1920x1080"));
}

TEST(organizer_episode_metadata) {
    const auto parsed = parseFileName("Breaking.Bad.S01E02.720p.WEB-DL.x264-GROUP.mkv");
    CHECK(parsed.isEpisode);
    CHECK_EQ(parsed.title, std::string("Breaking Bad"));
    CHECK_EQ(parsed.season, 1);
    CHECK_EQ(parsed.episode, 2);
    CHECK_EQ(parsed.quality, std::string("720p"));
    CHECK_EQ(parsed.source, std::string("web-dl"));
    CHECK_EQ(parsed.videoCodec, std::string("x264"));
    CHECK_EQ(parsed.releaseGroup, std::string("GROUP"));
    CHECK_EQ(parsed.seasonEpisodeTag(), std::string("S01E02"));
    CHECK(parsed.kind == MediaKind::Video);
}

TEST(organizer_multi_episode) {
    const auto parsed = parseFileName("Show.S01E01E02.1080p.mkv");
    CHECK(parsed.isEpisode);
    CHECK_EQ(parsed.episode, 1);
    CHECK_EQ(parsed.episodeEnd, 2);
    CHECK_EQ(parsed.seasonEpisodeTag(), std::string("S01E01-E02"));
}

TEST(organizer_season_word_forms) {
    const auto wordForm = parseFileName("The Office Season 3 Episode 14.avi");
    CHECK(wordForm.isEpisode);
    CHECK_EQ(wordForm.season, 3);
    CHECK_EQ(wordForm.episode, 14);

    const auto xForm = parseFileName("Friends 3x07.mkv");
    CHECK(xForm.isEpisode);
    CHECK_EQ(xForm.season, 3);
    CHECK_EQ(xForm.episode, 7);
}

TEST(organizer_arabic_title) {
    const auto parsed = parseFileName("مسلسل.الحب.S02E05.1080p.mkv");
    CHECK(parsed.isEpisode);
    CHECK_EQ(parsed.season, 2);
    CHECK_EQ(parsed.episode, 5);
    CHECK(parsed.title.find("مسلسل") != std::string::npos);
    CHECK(parsed.displayTitle().find("S02E05") != std::string::npos);
}

TEST(organizer_movie_year_and_tags) {
    const auto parsed = parseFileName("The.Matrix.1999.1080p.BluRay.x264-GROUP.mkv");
    CHECK(!parsed.isEpisode);
    CHECK_EQ(parsed.title, std::string("The Matrix"));
    CHECK_EQ(parsed.year, 1999);
    CHECK_EQ(parsed.quality, std::string("1080p"));
    CHECK_EQ(parsed.source, std::string("bluray"));
    CHECK_EQ(parsed.displayTitle(), std::string("[Movie] The Matrix (1999)"));
}

TEST(organizer_year_inside_title_is_kept) {
    const auto parsed = parseFileName("Blade Runner 2049 (2017).mkv");
    CHECK_EQ(parsed.title, std::string("Blade Runner 2049"));
    CHECK_EQ(parsed.year, 2017);
}

TEST(organizer_edition_and_flags) {
    const auto cut = parseFileName("Apocalypse.Now.1979.Directors.Cut.1080p.mkv");
    CHECK_EQ(cut.edition, std::string("Director's Cut"));

    const auto sample = parseFileName("Movie.2020.sample.mkv");
    CHECK(sample.isSample);

    const auto trailer = parseFileName("Movie.2020.trailer.mkv");
    CHECK(trailer.isTrailer);
}

TEST(organizer_season_folder) {
    CHECK_EQ(seasonFromFolderName("Season 2"), 2);
    CHECK_EQ(seasonFromFolderName("S03"), 3);
    CHECK_EQ(seasonFromFolderName("Series 1"), 1);
    CHECK_EQ(seasonFromFolderName("02"), 2);
    CHECK_EQ(seasonFromFolderName("Movies"), 0);
}

TEST(organizer_infer_series_context) {
    auto parsed = parseFileName("/media/Show Name/Season 2/Show.Name.S02E04.mkv");
    CHECK(parsed.isEpisode);
    CHECK_EQ(parsed.season, 2);
    CHECK_EQ(parsed.episode, 4);
    inferSeriesContext("/media/Show Name/Season 2/Show.Name.S02E04.mkv", parsed);
    CHECK_EQ(parsed.title, std::string("Show Name"));
}

TEST(organizer_series_key_groups_seasons) {
    const auto a = parseFileName("Show.S01E01.mkv");
    const auto b = parseFileName("Show.S01E09.mkv");
    const auto c = parseFileName("Show.S02E01.mkv");
    CHECK_EQ(a.seriesKey(), b.seriesKey());
    CHECK(a.seriesKey() != c.seriesKey());
    CHECK(sameSeries(a, b));
}

TEST(organizer_plans_movies_and_episodes) {
    std::vector<MediaRecord> records;
    MediaRecord movie;
    movie.id = 1;
    movie.path = "/lib/Inception.2010.1080p.mkv";
    movie.title = "Inception";
    movie.year = 2010;
    movie.quality = "1080p";
    MediaRecord episode;
    episode.id = 2;
    episode.path = "/lib/Show.S01E02.mkv";
    episode.title = "Breaking Bad";
    episode.season = 1;
    episode.episode = 2;
    records.push_back(movie);
    records.push_back(episode);

    const auto plan = planRenames(records, "/lib");
    CHECK_EQ(plan.size(), static_cast<size_t>(2));
    CHECK_EQ(plan[0].target, fs::join(fs::join("/lib", "Movies"), "Inception (2010) - 1080p.mkv"));
    CHECK_EQ(plan[1].target, fs::join(fs::join(fs::join(fs::join("/lib", "TV Shows"), "Breaking Bad"), "Season 01"),
                                     "Breaking Bad - S01E02.mkv"));
    CHECK_EQ(plan[0].conflict, false);
}

TEST(organizer_only_moves_when_applied) {
    const std::string root = fs::tempDir() + "/mss_org_" + std::to_string(timeutil::nowUnix());
    fs::ensureDirectory(root);
    const std::string source = fs::join(root, "Some.Movie.2019.mkv");
    fs::writeFileAtomic(source, "x");

    MediaRecord movie;
    movie.id = 7;
    movie.path = source;
    movie.title = "Some Movie";
    movie.year = 2019;

    const auto plan = planRenames({movie}, root);
    CHECK_EQ(plan.size(), static_cast<size_t>(1));
    // Planning must not touch the disk.
    CHECK(fs::isRegularFile(source));

    std::vector<RenameEntry> done;
    std::string error;
    CHECK(applyRenames(plan, done, error));
    CHECK_EQ(done.size(), static_cast<size_t>(1));
    CHECK(fs::isRegularFile(done[0].target));
    CHECK(!fs::isRegularFile(source));
}

TEST(organizer_flags_an_existing_target) {
    const std::string root = fs::tempDir() + "/mss_orgc_" + std::to_string(timeutil::nowUnix());
    fs::ensureDirectory(root);
    const std::string source = fs::join(root, "Clash.2020.mkv");
    fs::writeFileAtomic(source, "x");
    const std::string movies = fs::join(root, "Movies");
    fs::ensureDirectory(movies);
    fs::writeFileAtomic(fs::join(movies, "Clash (2020).mkv"), "y");

    MediaRecord movie;
    movie.id = 9;
    movie.path = source;
    movie.title = "Clash";
    movie.year = 2020;

    const auto plan = planRenames({movie}, root);
    CHECK_EQ(plan.size(), static_cast<size_t>(1));
    CHECK(plan[0].conflict);

    std::vector<RenameEntry> done;
    std::string error;
    CHECK(applyRenames(plan, done, error));
    CHECK_EQ(done.size(), static_cast<size_t>(0));
    CHECK(fs::isRegularFile(source));
}
