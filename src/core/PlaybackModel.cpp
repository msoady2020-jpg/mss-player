#include "mss/core/PlaybackModel.h"

#include <algorithm>
#include <cmath>

namespace mss {

void PlaybackModel::setQueue(std::vector<PlaybackEntry> entries, size_t index) {
    queue_ = std::move(entries);
    index_ = queue_.empty() ? 0 : std::min(index, queue_.size() - 1);
}

void PlaybackModel::clearQueue() {
    queue_.clear();
    index_ = 0;
    snapshot_ = PlayerSnapshot{};
    loop_ = LoopRange{};
}

bool PlaybackModel::hasCurrent() const { return !queue_.empty() && index_ < queue_.size(); }

const PlaybackEntry* PlaybackModel::current() const { return hasCurrent() ? &queue_[index_] : nullptr; }

const PlaybackEntry* PlaybackModel::at(size_t index) const {
    return index < queue_.size() ? &queue_[index] : nullptr;
}

bool PlaybackModel::advance(bool wrap) {
    if (queue_.empty()) return false;
    if (index_ + 1 < queue_.size()) {
        ++index_;
        return true;
    }
    if (wrap && !queue_.empty()) {
        index_ = 0;
        return true;
    }
    return false;
}

bool PlaybackModel::back(bool wrap) {
    if (queue_.empty()) return false;
    if (index_ > 0) {
        --index_;
        return true;
    }
    if (wrap) {
        index_ = queue_.size() - 1;
        return true;
    }
    return false;
}

bool PlaybackModel::jumpTo(size_t index) {
    if (index >= queue_.size()) return false;
    index_ = index;
    return true;
}

void PlaybackModel::replaceCurrentDuration(double duration) {
    if (hasCurrent() && duration > 0.0) queue_[index_].duration = duration;
}

EndAction PlaybackModel::onEnded() const {
    if (repeat_ == RepeatMode::One) return EndAction::RepeatCurrent;
    if (queue_.empty()) return EndAction::Stop;
    if (index_ + 1 < queue_.size()) return autoplayNext_ ? EndAction::Advance : EndAction::Stop;
    if (repeat_ == RepeatMode::All && queue_.size() > 1) return EndAction::LoopQueue;
    return EndAction::Stop;
}

void PlaybackModel::setLoopA(double seconds) {
    loop_.a = std::max(0.0, seconds);
    if (loop_.b && *loop_.b <= *loop_.a) loop_.b.reset();
}

void PlaybackModel::setLoopB(double seconds) {
    loop_.b = std::max(0.0, seconds);
    if (loop_.a && *loop_.b <= *loop_.a) loop_.a.reset();
}

void PlaybackModel::clearLoop() { loop_ = LoopRange{}; }

std::optional<double> PlaybackModel::loopSeekTarget(double position) const {
    if (!loop_.active()) return std::nullopt;
    if (position >= *loop_.b) return *loop_.a;
    return std::nullopt;
}

void PlaybackModel::setSpeed(double speed) {
    const double clamped = std::min(4.0, std::max(0.25, speed));
    snapshot_.speed = clamped;
}

void PlaybackModel::setVolume(double volume) {
    snapshot_.volume = std::min(1.0, std::max(0.0, volume));
}

void PlaybackModel::toggleMute() { snapshot_.muted = !snapshot_.muted; }

double PlaybackModel::frameStepSeconds() const {
    const double fps = snapshot_.fps > 1.0 ? snapshot_.fps : 24.0;
    return 1.0 / fps;
}

double PlaybackModel::resumeTarget(double savedPosition, bool autoResume) const {
    if (!autoResume) return 0.0;
    const double total = duration() > 0.0 ? duration() : (current() ? current()->duration : 0.0);
    if (savedPosition <= 5.0) return 0.0;
    if (total > 0.0 && savedPosition >= total * 0.95) return 0.0;
    return savedPosition;
}

bool PlaybackModel::shouldMarkFinished(double position, double duration) {
    return duration > 0.0 && position >= duration * 0.95;
}

double PlaybackModel::clampPosition(double position, double duration) {
    if (!(position > 0.0)) return 0.0;
    if (duration > 0.0 && position > duration) return duration;
    return position;
}

}  // namespace mss
