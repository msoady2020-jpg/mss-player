#include "mss/media/SleepTimer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mss::media {

void SleepTimer::start(int minutes, SleepAction action) {
    const int clamped = clampMinutes(minutes);
    if (clamped <= 0) {
        cancel();
        return;
    }
    active_ = true;
    remainingSec_ = static_cast<double>(clamped) * 60.0;
    action_ = action;
}

void SleepTimer::cancel() {
    active_ = false;
    remainingSec_ = 0.0;
}

void SleepTimer::tick(double seconds) {
    if (!active_) return;
    if (seconds <= 0.0) return;
    remainingSec_ = std::max(0.0, remainingSec_ - seconds);
}

int SleepTimer::remainingMinutes() const {
    if (!active_) return 0;
    return static_cast<int>(std::ceil(remainingSec_ / 60.0));
}

std::string SleepTimer::countdown() const {
    if (!active_) return {};
    return formatCountdown(remainingSec_);
}

std::string SleepTimer::formatCountdown(double seconds) {
    const int total = std::max(0, static_cast<int>(std::lround(seconds)));
    const int hours = total / 3600;
    const int minutes = (total % 3600) / 60;
    const int secs = total % 60;
    char buffer[32];
    if (hours > 0) {
        std::snprintf(buffer, sizeof buffer, "%d:%02d:%02d", hours, minutes, secs);
    } else {
        std::snprintf(buffer, sizeof buffer, "%d:%02d", minutes, secs);
    }
    return buffer;
}

int SleepTimer::clampMinutes(int minutes) {
    if (minutes <= 0) return 0;
    return std::min(minutes, 24 * 60);
}

}  // namespace mss::media
