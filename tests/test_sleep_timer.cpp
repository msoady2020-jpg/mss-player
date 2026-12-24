#include <string>

#include "mss/media/SleepTimer.h"
#include "test_framework.h"

using namespace mss::media;

TEST(sleep_timer_counts_down_and_fires) {
    SleepTimer timer;
    timer.start(30, SleepAction::StopPlayback);
    CHECK(timer.active());
    CHECK(!timer.due());
    timer.tick(60.0 * 29.0);
    CHECK(!timer.due());
    timer.tick(61.0);
    CHECK(timer.due());
    CHECK_EQ(static_cast<int>(timer.action()), static_cast<int>(SleepAction::StopPlayback));
}

TEST(sleep_timer_cancel_and_zero) {
    SleepTimer timer;
    timer.start(0, SleepAction::ShutDown);
    CHECK(!timer.active());
    timer.start(15, SleepAction::ShutDown);
    CHECK(timer.active());
    timer.cancel();
    CHECK(!timer.active());
    CHECK(!timer.due());
}

TEST(sleep_timer_formats_its_countdown) {
    CHECK_EQ(SleepTimer::formatCountdown(0), std::string("0:00"));
    CHECK_EQ(SleepTimer::formatCountdown(59), std::string("0:59"));
    CHECK_EQ(SleepTimer::formatCountdown(90), std::string("1:30"));
    CHECK_EQ(SleepTimer::formatCountdown(3661), std::string("1:01:01"));
}

TEST(sleep_timer_clamps_absurd_values) {
    CHECK_EQ(SleepTimer::clampMinutes(-5), 0);
    CHECK_EQ(SleepTimer::clampMinutes(5000), 1440);
}
