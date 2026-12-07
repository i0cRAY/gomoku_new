#include <gtest/gtest.h>

#include "../qt_wait.h"
#include "platform/qt_clock.h"

// QtClock 是正式程式的時間來源（design §4.7），用真的時間確認它會前進、Timer 會觸發與停止

TEST(QtClockTest, R3_NowIncreases) {
    QtClock clock;
    const TimeMs start = clock.now();
    processEventsFor(30);
    EXPECT_GE(clock.now() - start, 25);
}

TEST(QtClockTest, R3_TimerFiresAndStops) {
    QtClock clock;
    int fired = 0;
    auto timer = clock.createTimer(10, [&] { ++fired; });
    EXPECT_FALSE(timer->isActive());
    timer->start();
    EXPECT_TRUE(timer->isActive());
    ASSERT_TRUE(waitUntil([&] { return fired >= 2; }, 1000));
    timer->stop();
    EXPECT_FALSE(timer->isActive());
    const int afterStop = fired;
    processEventsFor(50);
    EXPECT_EQ(fired, afterStop);
}
