#pragma once

#include <cstdint>
#include <deque>

namespace mss::adaptive {

// Watches playback statistics and decides when the picture pipeline is too
// expensive for the machine. Suggestions are advisory: the UI asks before it
// disables anything, and every stage can be re-enabled by hand.
class PerfMonitor {
public:
    struct Sample {
        double fps = 0.0;
        int64_t droppedFrames = 0;
        int64_t presentedFrames = 0;
        double intervalSec = 0.0;
    };

    void addSample(double fps, int64_t droppedFrames, int64_t presentedFrames, double intervalSec);
    void reset();

    [[nodiscard]] double averageFps() const;
    [[nodiscard]] double dropRatio() const;
    [[nodiscard]] size_t sampleCount() const { return samples_.size(); }
    [[nodiscard]] bool shouldSuggestDowngrade() const;
    [[nodiscard]] bool shouldSuggestUpgrade() const;
    [[nodiscard]] int badWindows() const { return badWindows_; }

    static constexpr size_t kWindow = 20;

private:
    std::deque<Sample> samples_;
    int badWindows_ = 0;
    int goodWindows_ = 0;
};

}  // namespace mss::adaptive
