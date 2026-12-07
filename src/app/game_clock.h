#pragma once

#include <functional>
#include <memory>

#include "core/clock.h"
#include "core/types.h"

// 對局時鐘（design §4.7）：把 Clock 的時間換成對局時間，執行中每 50 ms 呼叫一次 onTick。
// 純 C++：正式程式注入 QtClock，測試注入 ManualClock
class GameClock {
public:
    static constexpr TimeMs kTickInterval = 50;

    explicit GameClock(Clock&);  // Clock 必須比 GameClock 活得久

    void start(TimeMs startAt);  // 從 startAt 起算（倒數開始時傳 −3000，spec G2）
    void stop();
    bool isRunning() const;
    TimeMs now() const;  // 沒在跑時回傳 start 傳入的起點（和改用 Clock 之前相同）

    std::function<void(TimeMs now)> onTick;

private:
    Clock& clock;
    std::unique_ptr<Timer> timer;
    TimeMs origin = 0;       // start 時傳入的對局時間
    TimeMs startedAt = 0;    // start 時 Clock 的時間
    bool running = false;
};
