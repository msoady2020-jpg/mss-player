// The engine is optional at runtime: libmpv is loaded from a DLL beside the exe.
// When it is missing, every accessor used to call a null function pointer, which
// is a jump to address 0 - the crash on the user's machine. Nothing here may
// dereference the library unless it actually loaded.

#include <string>

#include "mss/media/MpvEngine.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::media;

namespace {

// An engine that was never initialized has no mpv handle at all, which is the
// same state a missing mpv-2.dll leaves behind.
struct BareEngine {
    MpvEngine engine;
};

}  // namespace

TEST(engine_without_libmpv_reports_unavailable_and_never_crashes) {
    BareEngine bare;
    auto& engine = bare.engine;

    CHECK(!engine.isAvailable());

    const PlayerSnapshot snapshot = engine.snapshot();
    CHECK(snapshot.positionSec == 0.0);
    CHECK(snapshot.durationSec == 0.0);
    CHECK(engine.tracks().empty());
    CHECK(engine.chapters().empty());

    engine.play();
    engine.pause();
    engine.togglePause();
    engine.seekTo(10.0);
    engine.seekBy(5.0);
    engine.setVolume(1.5);
    engine.setMuted(true);
    engine.setSpeed(1.25);
    engine.setAudioTrack(1);
    engine.setSubtitleTrack(1);
    engine.stop();
    engine.stepFrame(1);
    engine.stepFrame(-1);
    // Nothing is loaded, so a frame step does nothing at all - and in particular
    // it does not leave the button that asks for one dead waiting for a step that
    // was never issued.
    CHECK(!engine.frameStepPending());

    std::string error;
    const bool opened = engine.open("C:/does-not-matter.mp4", 0.0, error);
    CHECK(!opened);
    CHECK(!error.empty());
}

TEST(opening_a_file_without_an_engine_returns_an_error) {
    MpvEngine engine;
    std::string error;
    const bool opened = engine.open("D:/MSS Player/فيديوهات/New folder/clip.mp4", 0.0, error);
    CHECK(!opened);
    CHECK(!error.empty());
    CHECK(engine.snapshot().path.empty());
}

TEST(initialize_without_a_loadable_library_fails_cleanly) {
    // This is the user's machine: mpv-2.dll is not beside the exe, so
    // LoadLibrary fails with error 126 and every mpv_* pointer stays null.
    MpvEngine engine;
    EngineConfig config;
    std::string error;
    const bool initialized = engine.initialize(config, error);
    if (initialized) {
        // A machine that does have libmpv proves nothing here; leave it clean.
        engine.shutdown();
        return;
    }
    CHECK(!error.empty());
    CHECK(!engine.isAvailable());
    std::string openError;
    CHECK(!engine.open("D:/MSS Player/New folderفيديوهات/clip.mp4", 0.0, openError));
    CHECK(!openError.empty());
    CHECK(engine.snapshot().positionSec == 0.0);
    CHECK(engine.tracks().empty());
    engine.play();
    engine.setVolume(1.2);
    engine.stop();
}
