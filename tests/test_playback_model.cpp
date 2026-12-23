#include <string>
#include <vector>

#include "mss/core/PlaybackModel.h"
#include "test_framework.h"

using namespace mss;

namespace {

std::vector<PlaybackEntry> episodes() {
    return {{1, "/media/e1.mkv", "Episode 1", 1800.0, 0.0},
            {2, "/media/e2.mkv", "Episode 2", 1800.0, 0.0},
            {3, "/media/e3.mkv", "Episode 3", 1800.0, 0.0}};
}

}  // namespace

TEST(playback_queue_navigation) {
    PlaybackModel model;
    model.setQueue(episodes());
    CHECK_EQ(model.queueSize(), static_cast<size_t>(3));
    CHECK(model.hasCurrent());
    CHECK_EQ(model.current()->title, std::string("Episode 1"));

    CHECK(model.advance());
    CHECK_EQ(model.current()->title, std::string("Episode 2"));
    CHECK(model.back());
    CHECK_EQ(model.current()->title, std::string("Episode 1"));

    CHECK(model.back());  // wraps to the end
    CHECK_EQ(model.current()->title, std::string("Episode 3"));
    CHECK(model.advance());
    CHECK_EQ(model.current()->title, std::string("Episode 1"));
}

TEST(playback_end_actions) {
    PlaybackModel model;
    model.setQueue(episodes());
    CHECK(model.onEnded() == EndAction::Advance);

    model.setRepeat(RepeatMode::One);
    CHECK(model.onEnded() == EndAction::RepeatCurrent);

    model.setRepeat(RepeatMode::Off);
    model.jumpTo(2);
    CHECK(model.onEnded() == EndAction::Stop);

    model.setRepeat(RepeatMode::All);
    CHECK(model.onEnded() == EndAction::LoopQueue);

    model.setAutoplayNext(false);
    model.jumpTo(0);
    CHECK(model.onEnded() == EndAction::Stop);
}

TEST(playback_ab_loop) {
    PlaybackModel model;
    model.setQueue(episodes());
    model.setLoopA(10.0);
    CHECK(!model.loopActive());
    model.setLoopB(20.0);
    CHECK(model.loopActive());
    CHECK(!model.loopSeekTarget(15.0).has_value());
    const auto target = model.loopSeekTarget(20.5);
    CHECK(target.has_value());
    CHECK_NEAR(*target, 10.0, 1e-9);
    model.clearLoop();
    CHECK(!model.loopActive());
}

TEST(playback_loop_ignores_invalid_range) {
    PlaybackModel model;
    model.setLoopA(30.0);
    model.setLoopB(10.0);   // before A: A is dropped
    CHECK(!model.loopActive());
}

TEST(playback_resume_rules) {
    PlaybackModel model;
    model.setQueue(episodes());
    PlayerSnapshot snapshot;
    snapshot.durationSec = 1800.0;
    model.update(snapshot);

    CHECK_NEAR(model.resumeTarget(300.0, true), 300.0, 1e-9);
    CHECK_NEAR(model.resumeTarget(300.0, false), 0.0, 1e-9);
    CHECK_NEAR(model.resumeTarget(3.0, true), 0.0, 1e-9);       // too early
    CHECK_NEAR(model.resumeTarget(1790.0, true), 0.0, 1e-9);    // effectively finished
}

TEST(playback_finished_threshold) {
    CHECK(!PlaybackModel::shouldMarkFinished(100.0, 1800.0));
    CHECK(PlaybackModel::shouldMarkFinished(1750.0, 1800.0));
    CHECK(!PlaybackModel::shouldMarkFinished(10.0, 0.0));
    CHECK_NEAR(PlaybackModel::clampPosition(-5.0, 100.0), 0.0, 1e-9);
    CHECK_NEAR(PlaybackModel::clampPosition(150.0, 100.0), 100.0, 1e-9);
}

TEST(playback_speed_volume_frame_step) {
    PlaybackModel model;
    PlayerSnapshot snapshot;
    snapshot.fps = 25.0;
    model.update(snapshot);
    CHECK_NEAR(model.frameStepSeconds(), 0.04, 1e-9);

    model.setSpeed(99.0);
    CHECK_NEAR(model.snapshot().speed, 4.0, 1e-9);
    model.setSpeed(0.01);
    CHECK_NEAR(model.snapshot().speed, 0.25, 1e-9);

    model.setVolume(2.0);
    CHECK_NEAR(model.snapshot().volume, 1.0, 1e-9);
    model.toggleMute();
    CHECK(model.snapshot().muted);
}

TEST(playback_duration_backfill) {
    PlaybackModel model;
    model.setQueue({{1, "/media/a.mkv", "A", 0.0, 0.0}});
    model.replaceCurrentDuration(1234.0);
    CHECK_NEAR(model.current()->duration, 1234.0, 1e-9);
    CHECK_NEAR(model.resumeTarget(600.0, true), 600.0, 1e-9);
}
