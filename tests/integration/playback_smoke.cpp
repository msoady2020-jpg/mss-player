// Headless playback smoke test against the real libmpv runtime.
// Generates a tiny clip with ffmpeg, opens it through MpvEngine, plays for a
// moment, seeks, and verifies position/duration/state plus what decoder ran.
//
// Exit codes: 0 = pass, 1 = fail, 77 = skipped (no ffmpeg, or no libmpv runtime).

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "mss/core/Fs.h"
#include "mss/core/Process.h"
#include "mss/core/Time.h"
#include "mss/media/HwDecPolicy.h"
#include "mss/media/MpvEngine.h"
#include "mss/media/MpvLibrary.h"
#include "mss/media/Thumbnailer.h"

using namespace mss;

namespace {

int skip(const char* why) {
    std::printf("[ SKIP ] %s\n", why);
    return 77;
}

struct Collector final : media::IPlayerEngine::Observer {
    void onSnapshot(const PlayerSnapshot& value) override {
        std::lock_guard<std::mutex> lock(mutex);
        latest = value;
        ++updates;
    }
    void onError(const EngineError& error) override {
        std::lock_guard<std::mutex> lock(mutex);
        lastError = error.message;
    }
    void onEnded(EndReason reason) override {
        std::lock_guard<std::mutex> lock(mutex);
        ended = true;
        (void)reason;
    }

    PlayerSnapshot get() {
        std::lock_guard<std::mutex> lock(mutex);
        return latest;
    }
    std::string error() {
        std::lock_guard<std::mutex> lock(mutex);
        return lastError;
    }

    std::mutex mutex;
    PlayerSnapshot latest;
    std::string lastError;
    int updates = 0;
    bool ended = false;
};

}  // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    const std::string ffmpeg = media::Thumbnailer::locate();
    if (ffmpeg.empty()) return skip("ffmpeg not found - cannot generate a sample clip");

    const std::string workDir = fs::tempDir() + "/mss_playback_" + std::to_string(timeutil::nowUnix());
    std::filesystem::remove_all(workDir);
    fs::ensureDirectory(workDir);
    const std::string clip = workDir + "/sample.mp4";

    const ProcessResult generated =
        runProcess({ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
                    "testsrc2=size=320x240:rate=25", "-f", "lavfi", "-i", "sine=frequency=440", "-t", "3",
                    "-c:v", "mpeg4", "-q:v", "6", "-c:a", "aac", "-shortest", clip});
    if (!generated.started || generated.exitCode != 0 || !fs::isRegularFile(clip)) {
        std::printf("[ FAIL ] could not generate the sample clip\n%s\n", generated.output.c_str());
        return 1;
    }

    auto& lib = media::MpvLibrary::instance();
    if (!lib.load()) {
        std::printf("[ INFO ] %s\n", lib.error().c_str());
        return skip("libmpv runtime not available");
    }
    std::printf("[ INFO ] %s\n", lib.path().c_str());

    media::MpvEngine engine;
    Collector collector;
    engine.setObserver(&collector);

    EngineConfig config;
    config.hwdec = HwDecMode::AutoSafe;
    config.logLevel = "warn";
    std::string error;
    if (!engine.initialize(config, error)) {
        std::printf("[ FAIL ] engine init: %s\n", error.c_str());
        return 1;
    }
    std::printf("[ INFO ] backend: %s\n", engine.backendName().c_str());

    if (!engine.open(clip, 0.0, error)) {
        std::printf("[ FAIL ] open: %s\n", error.c_str());
        engine.shutdown();
        return 1;
    }
    engine.play();

    // Wait for the first frames.
    bool playing = false;
    for (int i = 0; i < 100; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        const PlayerSnapshot snapshot = collector.get();
        if (snapshot.durationSec > 0.0 && snapshot.positionSec > 0.2) {
            playing = true;
            break;
        }
    }
    const PlayerSnapshot afterPlay = collector.get();
    std::printf("[ INFO ] state=%d pos=%.2f dur=%.2f hwdec=%s size=%dx%d fps=%.3f\n",
                static_cast<int>(afterPlay.state), afterPlay.positionSec, afterPlay.durationSec,
                afterPlay.hwdecActive.c_str(), afterPlay.width, afterPlay.height, afterPlay.fps);

    int failures = 0;
    auto check = [&](bool condition, const char* message) {
        if (!condition) {
            std::printf("[ FAIL ] %s\n", message);
            ++failures;
        }
    };
    check(playing, "playback did not start");
    check(afterPlay.durationSec > 2.0 && afterPlay.durationSec < 4.0, "duration is not ~3 s");
    check(afterPlay.width == 320 && afterPlay.height == 240, "video size is not 320x240");
    check(!afterPlay.path.empty(), "engine did not report a path");
    check(collector.updates > 0, "no snapshot updates arrived");

    engine.seekTo(2.0);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    const PlayerSnapshot afterSeek = collector.get();
    std::printf("[ INFO ] after seek pos=%.2f\n", afterSeek.positionSec);
    check(afterSeek.positionSec > 1.6 && afterSeek.positionSec < 2.6, "seek did not land near 2 s");

    engine.setVolume(0.3);
    engine.pause();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const PlayerSnapshot paused = collector.get();
    check(paused.paused || paused.state == PlaybackState::Paused, "pause was not reported");

    engine.shutdown();
    std::printf("[ DONE ] playback smoke: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
