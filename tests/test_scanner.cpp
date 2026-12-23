#include <filesystem>
#include <fstream>
#include <random>
#include <string>

#include "mss/core/Fs.h"
#include "mss/core/Str.h"
#include "mss/core/Time.h"
#include "test_framework.h"

using namespace mss;

namespace {

std::string makeTree(const std::string& tag) {
    static int counter = 0;
    static const unsigned seed = std::random_device{}();
    const std::string root = fs::tempDir() + "/mss_scan_" + tag + "_" + std::to_string(seed) + "_" +
                             std::to_string(counter++);
    std::filesystem::remove_all(root);
    fs::ensureDirectory(root);
    fs::ensureDirectory(root + "/Season 1");
    fs::ensureDirectory(root + "/Season 2");
    fs::ensureDirectory(root + "/.hidden");

    auto touch = [](const std::string& path, size_t bytes) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        std::string payload(bytes, 'M');
        out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    };

    touch(root + "/Movie.2020.1080p.mkv", 40 * 1024);
    touch(root + "/Show.S01E01.mp4", 40 * 1024);
    touch(root + "/Season 1/Show.S01E02.mkv", 40 * 1024);
    touch(root + "/Season 2/Show.S02E01.mkv", 40 * 1024);
    touch(root + "/.hidden/secret.mkv", 40 * 1024);
    touch(root + "/sample-clip.mkv", 2 * 1024);       // too small and a sample
    touch(root + "/notes.txt", 40 * 1024);            // not media
    touch(root + "/Movie.2020.sample.mkv", 20 * 1024); // sample by name
    return root;
}

}  // namespace

TEST(scanner_finds_media_recursively) {
    const std::string root = makeTree("recursive");
    const auto files = fs::scanFolder(root);
    CHECK_EQ(files.size(), static_cast<size_t>(4));
    for (const auto& file : files) {
        CHECK(fs::isMediaFile(file.path));
        CHECK(file.size >= 16 * 1024);
    }
}

TEST(scanner_skips_hidden_and_samples) {
    const std::string root = makeTree("skip");
    const auto files = fs::scanFolder(root);
    for (const auto& file : files) {
        CHECK(file.path.find(".hidden") == std::string::npos);
        CHECK(file.path.find("sample") == std::string::npos);
        CHECK(file.path.find("notes.txt") == std::string::npos);
    }
}

TEST(scanner_non_recursive) {
    const std::string root = makeTree("flat");
    fs::ScanOptions options;
    options.recursive = false;
    const auto files = fs::scanFolder(root, options);
    CHECK_EQ(files.size(), static_cast<size_t>(2));
    for (const auto& file : files) CHECK(file.relativePath.find('/') == std::string::npos);
}

TEST(scanner_orders_naturally) {
    const std::string root = makeTree("order");
    const auto files = fs::scanFolder(root);
    CHECK(files.size() >= 2);
    for (size_t i = 1; i < files.size(); ++i) {
        CHECK(str::naturalCompare(files[i - 1].relativePath, files[i].relativePath) <= 0);
    }
}

TEST(scanner_missing_folder_is_empty) {
    const auto files = fs::scanFolder("/definitely/not/a/folder");
    CHECK_EQ(files.size(), static_cast<size_t>(0));
}

TEST(fs_extension_helpers) {
    CHECK(fs::isMediaFile("movie.MKV"));
    CHECK(fs::isMediaFile("song.flac"));
    CHECK(!fs::isMediaFile("movie.srt"));
    CHECK(fs::isSubtitleFile("movie.srt"));
    CHECK(fs::kindOf("clip.mp4") == MediaKind::Video);
    CHECK(fs::kindOf("track.mp3") == MediaKind::Audio);
    CHECK_EQ(fs::stem("/media/The.Matrix.1999.mkv"), std::string("The.Matrix.1999"));
    CHECK_EQ(fs::extensionLower("/media/Clip.MP4"), std::string("mp4"));
}

TEST(fs_sidecar_subtitles) {
    const std::string root = fs::tempDir() + "/mss_sidecar_" + std::to_string(timeutil::nowUnix());
    fs::ensureDirectory(root);
    const std::string media = root + "/Movie.mkv";
    fs::writeFileAtomic(media, "x");
    fs::writeFileAtomic(root + "/Movie.ar.srt", "1");
    fs::writeFileAtomic(root + "/Movie.en.ass", "1");
    fs::writeFileAtomic(root + "/Other.srt", "1");

    const auto found = fs::findSidecarSubtitles(media);
    CHECK_EQ(found.size(), static_cast<size_t>(2));
    // The returned path uses the platform separator, so build the expectation
    // with the same helper instead of hard-coding "/".
    CHECK_EQ(fs::subtitleSidecarFor(media, "ar"), fs::join(root, "Movie.ar.srt"));
}
