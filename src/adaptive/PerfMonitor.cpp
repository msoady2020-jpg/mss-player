#include "mss/adaptive/PerfMonitor.h"

#include <algorithm>
#include <numeric>

namespace mss::adaptive {

void PerfMonitor::addSample(double fps, int64_t droppedFrames, int64_t presentedFrames, double intervalSec) {
    Sample sample;
    sample.fps = fps;
    sample.droppedFrames = droppedFrames;
    sample.presentedFrames = presentedFrames;
    sample.intervalSec = intervalSec;
    samples_.push_back(sample);
    while (samples_.size() > kWindow) samples_.pop_front();

    if (dropRatio() > 0.08) {
        ++badWindows_;
        goodWindows_ = 0;
    } else if (dropRatio() < 0.02) {
        ++goodWindows_;
        badWindows_ = 0;
    }
}

void PerfMonitor::reset() {
    samples_.clear();
    badWindows_ = 0;
    goodWindows_ = 0;
}

double PerfMonitor::averageFps() const {
    if (samples_.empty()) return 0.0;
    double total = 0.0;
    int counted = 0;
    for (const auto& sample : samples_) {
        if (sample.fps > 0.0) {
            total += sample.fps;
            ++counted;
        }
    }
    return counted > 0 ? total / counted : 0.0;
}

double PerfMonitor::dropRatio() const {
    int64_t dropped = 0;
    int64_t presented = 0;
    for (const auto& sample : samples_) {
        dropped += std::max<int64_t>(0, sample.droppedFrames);
        presented += std::max<int64_t>(0, sample.presentedFrames);
    }
    const int64_t total = dropped + presented;
    if (total <= 0) return 0.0;
    return static_cast<double>(dropped) / static_cast<double>(total);
}

bool PerfMonitor::shouldSuggestDowngrade() const {
    return samples_.size() >= 8 && dropRatio() > 0.08;
}

bool PerfMonitor::shouldSuggestUpgrade() const {
    return samples_.size() >= kWindow && dropRatio() < 0.005 && goodWindows_ >= 10;
}

}  // namespace mss::adaptive
