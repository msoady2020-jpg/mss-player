// Real-media checks: generates tiny clips with ffmpeg, then exercises the probe,
// thumbnail, scene-detection and library-scanning paths on actual files.
// Exits 0 with a "skipped" note when the ffmpeg tools are not installed.

#include <cstdio>
#include <filesystem>
#include <string>

#include "mss/core/Fs.h"
#include "mss/core/Process.h"
#include "mss/core/Str.h"
#include "mss/core/Time.h"
#include "mss/library/LibraryScanner.h"
#include "mss/library/Repository.h"
#include "mss/media/MediaProbe.h"
#include "mss/media/SceneDetector.h"
#include "mss/media/Thumbnailer.h"
#include "test_framework.h"

using namespace mss;

namespace {

std::string gWorkDir;
std::string gFfmpeg;
std::string gFfprobe;

bool makeClip(const std::string& path, int seconds = 3) {
    const ProcessResult result = runProcess(
        {gFfmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
         "testsrc2=size=320x240:rate=25", "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000", "-t",
         std::to_string(seconds), "-c:v", "mpeg4", "-q:v", "6", "-c:a", "aac", "-shortest", path});
    return result.started && result.exitCode == 0 && fs::isRegularFile(path);
}

}  // namespace

int main() {
    gFfmpeg = media::Thumbnailer::locate();
    gFfprobe = media::MediaProbe::locate();
    if (gFfmpeg.empty() || gFfprobe.empty()) {
        std::printf("[ SKIP ] ffmpeg/ffprobe not found - media integration checks skipped\n");
        return 0;
    }
    std::printf("[ INFO ] ffmpeg: %s\n", gFfmpeg.c_str());
    std::printf("[ INFO ] ffprobe: %s\n", gFfprobe.c_str());

    gWorkDir = fs::tempDir() + "/mss_media_" + std::to_string(timeutil::nowUnix());
    std::filesystem::remove_all(gWorkDir);
    fs::ensureDirectory(gWorkDir);

    const std::string clip = gWorkDir + "/sample.mp4";
    if (!makeClip(clip)) {
        std::printf("[ FAIL ] could not generate the sample clip with ffmpeg\n");
        return 1;
    }
    const int64_t clipSize = fs::fileSize(clip);
    std::printf("[ INFO ] generated clip: %lld bytes\n", static_cast<long long>(clipSize));

    media::MediaProbe probe(gFfprobe);
    const media::ProbeResult result = probe.probe(clip);
    CHECK(result.ok);
    CHECK(result.info.hasVideo);
    CHECK(result.info.hasAudio);
    CHECK_EQ(result.info.width, 320);
    CHECK_EQ(result.info.height, 240);
    CHECK_NEAR(result.info.durationSec, 3.0, 0.35);
    CHECK(result.info.fps > 20.0);
    CHECK_EQ(result.info.videoCodec, std::string("mpeg4"));

    // The packaged folder ships ffmpeg.exe without ffprobe.exe: the same facts
    // have to come out of ffmpeg's own header, or the quality passport and the
    // library would go blank on the user's machine.
    media::MediaProbe ffmpegOnly;
    ffmpegOnly.setFfmpegPath(gFfmpeg);
    CHECK(ffmpegOnly.available());
    const media::ProbeResult fromFfmpeg = ffmpegOnly.probe(clip);
    CHECK(fromFfmpeg.ok);
    CHECK(fromFfmpeg.info.hasVideo);
    CHECK(fromFfmpeg.info.hasAudio);
    CHECK_EQ(fromFfmpeg.info.width, 320);
    CHECK_EQ(fromFfmpeg.info.height, 240);
    CHECK_NEAR(fromFfmpeg.info.durationSec, 3.0, 0.35);
    CHECK(fromFfmpeg.info.fps > 20.0);
    CHECK_EQ(fromFfmpeg.info.videoCodec, std::string("mpeg4"));
    CHECK_EQ(fromFfmpeg.info.audioChannels, 1);
    CHECK_EQ(fromFfmpeg.info.audioSampleRate, std::string("48000"));
    CHECK(!fromFfmpeg.info.tracks.empty());
    std::printf("[ INFO ] ffmpeg-only probe: %dx%d %.2fs %s %s\n", fromFfmpeg.info.width, fromFfmpeg.info.height,
                fromFfmpeg.info.durationSec, fromFfmpeg.info.videoCodec.c_str(),
                fromFfmpeg.info.pixelFormat.c_str());

    media::Thumbnailer thumbnails(gFfmpeg, gWorkDir + "/thumbs");
    const std::string frame = thumbnails.thumbnail(clip, 1.5, 160);
    CHECK(!frame.empty());
    CHECK(fs::isRegularFile(frame));
    CHECK(fs::fileSize(frame) > 500);

    const auto strip = thumbnails.previewStrip(clip, result.info.durationSec, 4, 120);
    CHECK_EQ(strip.size(), static_cast<size_t>(4));
    for (const auto& path : strip) CHECK(fs::isRegularFile(path));

    // Scene detection: concatenate a test pattern and a flat colour so there is a
    // guaranteed hard cut, then look for at least one scene marker.
    const std::string partA = gWorkDir + "/a.mp4";
    const std::string partB = gWorkDir + "/b.mp4";
    runProcess({gFfmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
                "testsrc2=size=160x120:rate=10", "-t", "1", "-c:v", "mpeg4", partA});
    runProcess({gFfmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
                "color=c=red:size=160x120:rate=10", "-t", "1", "-c:v", "mpeg4", partB});
    fs::writeFileAtomic(gWorkDir + "/list.txt", "file '" + partA + "'\nfile '" + partB + "'\n");
    const std::string joined = gWorkDir + "/joined.mp4";
    runProcess({gFfmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "concat", "-safe", "0", "-i",
                gWorkDir + "/list.txt", "-c", "copy", joined});
    if (fs::isRegularFile(joined)) {
        media::SceneDetector detector(gFfmpeg);
        const auto scenes = detector.detect(joined, 0.3, 20);
        std::printf("[ INFO ] scene markers: %zu\n", scenes.size());
        CHECK(scenes.size() >= 1);
    }

    // Library scanning end-to-end: probe + organizer + SQLite.
    library::Repository repository;
    std::string error;
    CHECK(repository.open(gWorkDir + "/library.db", error));
    library::LibraryScanner scanner(repository, probe);
    const library::ScanSummary summary = scanner.scanFolder(gWorkDir, false);
    CHECK(summary.found >= 1);
    CHECK(summary.added >= 1);
    const auto items = repository.list();
    CHECK(!items.empty());
    for (const auto& item : items) {
        CHECK(item.duration > 0.0);
        CHECK(!item.title.empty());
    }
    repository.close();

    std::printf("[ DONE ] media integration: %d failures\n", mss_test::failureCount());
    return mss_test::failureCount() == 0 ? 0 : 1;
}
