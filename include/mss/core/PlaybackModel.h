#pragma once

#include <optional>
#include <string>
#include <vector>

#include "mss/core/Types.h"

namespace mss {

struct PlaybackEntry {
    int64_t id = 0;
    std::string path;
    std::string title;
    double duration = 0.0;
    double startPosition = 0.0;
};

enum class EndAction { Stop, RepeatCurrent, Advance, LoopQueue };

// UI-independent playback state: queue, repeat rules, A-B loop and resume
// decisions. The Qt layer only forwards engine snapshots into it and renders
// what comes back, so the behaviour is unit-testable without a video output.
class PlaybackModel {
public:
    void setQueue(std::vector<PlaybackEntry> entries, size_t index = 0);
    void clearQueue();
    [[nodiscard]] bool hasCurrent() const;
    [[nodiscard]] const PlaybackEntry* current() const;
    [[nodiscard]] const PlaybackEntry* at(size_t index) const;
    [[nodiscard]] size_t index() const { return index_; }
    [[nodiscard]] size_t queueSize() const { return queue_.size(); }
    [[nodiscard]] const std::vector<PlaybackEntry>& queue() const { return queue_; }

    bool advance(bool wrap = true);
    bool back(bool wrap = true);
    bool jumpTo(size_t index);
    void replaceCurrentDuration(double duration);

    void update(const PlayerSnapshot& snapshot) { snapshot_ = snapshot; }
    [[nodiscard]] const PlayerSnapshot& snapshot() const { return snapshot_; }
    [[nodiscard]] double position() const { return snapshot_.positionSec; }
    [[nodiscard]] double duration() const { return snapshot_.durationSec; }

    void setRepeat(RepeatMode mode) { repeat_ = mode; }
    [[nodiscard]] RepeatMode repeat() const { return repeat_; }
    [[nodiscard]] EndAction onEnded() const;

    void setLoopA(double seconds);
    void setLoopB(double seconds);
    void clearLoop();
    [[nodiscard]] bool loopActive() const { return loop_.active(); }
    [[nodiscard]] const LoopRange& loop() const { return loop_; }
    // Returns a seek target when playback passed the B point.
    [[nodiscard]] std::optional<double> loopSeekTarget(double position) const;

    void setSpeed(double speed);
    void setVolume(double volume);
    void toggleMute();
    [[nodiscard]] double frameStepSeconds() const;

    // Resume: ignores a saved position within the first 5 s or the last 5 % of
    // the file, and honours the auto-resume preference.
    [[nodiscard]] double resumeTarget(double savedPosition, bool autoResume) const;
    [[nodiscard]] static bool shouldMarkFinished(double position, double duration);
    [[nodiscard]] static double clampPosition(double position, double duration);

    void setAutoplayNext(bool value) { autoplayNext_ = value; }
    [[nodiscard]] bool autoplayNext() const { return autoplayNext_; }

private:
    std::vector<PlaybackEntry> queue_;
    size_t index_ = 0;
    PlayerSnapshot snapshot_;
    RepeatMode repeat_ = RepeatMode::Off;
    LoopRange loop_;
    bool autoplayNext_ = true;
};

}  // namespace mss
