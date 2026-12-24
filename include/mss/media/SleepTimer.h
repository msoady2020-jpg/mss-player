#pragma once

#include <string>

namespace mss::media {

// What happens when the sleep timer reaches zero.
enum class SleepAction { StopPlayback = 0, SleepComputer, ShutDown };

// Session state of the sleep timer. Pure logic: the UI ticks it once a second
// and the platform layer performs the action.
class SleepTimer {
public:
    void start(int minutes, SleepAction action);
    void cancel();
    void tick(double seconds);

    [[nodiscard]] bool active() const { return active_; }
    [[nodiscard]] bool due() const { return active_ && remainingSec_ <= 0.0; }
    [[nodiscard]] double remainingSeconds() const { return remainingSec_; }
    [[nodiscard]] int remainingMinutes() const;
    [[nodiscard]] SleepAction action() const { return action_; }
    [[nodiscard]] std::string countdown() const;  // "1:05:00" or "12:30"

    [[nodiscard]] static std::string formatCountdown(double seconds);
    [[nodiscard]] static int clampMinutes(int minutes);

private:
    bool active_ = false;
    double remainingSec_ = 0.0;
    SleepAction action_ = SleepAction::StopPlayback;
};

}  // namespace mss::media
