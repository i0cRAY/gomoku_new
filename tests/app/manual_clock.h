#pragma once

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "core/clock.h"

// 測試用的時鐘（design §4.7）：時間只在 advance 時前進，到期的 Timer 依時間順序同步觸發。
// 不必等待、不需要 event loop，結果是精確值
class ManualClock : public Clock {
public:
    ~ManualClock() override {
        for (ManualTimer* t : timers) {
            t->clock = nullptr;
        }
    }

    TimeMs now() const override { return current; }

    std::unique_ptr<Timer> createTimer(TimeMs interval, std::function<void()> callback) override {
        auto timer = std::make_unique<ManualTimer>(*this, interval, std::move(callback));
        timers.push_back(timer.get());
        return timer;
    }

    // 時間往前推 ms；這段時間內到期的 Timer（含剛好在終點到期的）依時間順序觸發，同一時刻依建立順序
    void advance(TimeMs ms) {
        const TimeMs target = current + ms;
        while (ManualTimer* next = nextDue(target)) {
            current = *next->due;
            next->due = current + next->interval;
            next->callback();  // callback 裡可以停止、重啟或刪除任何 Timer
        }
        current = target;
    }

    std::size_t activeTimerCount() const {
        return static_cast<std::size_t>(
            std::count_if(timers.begin(), timers.end(), [](const ManualTimer* t) { return t->isActive(); }));
    }

private:
    struct ManualTimer : Timer {
        ManualTimer(ManualClock& clock, TimeMs interval, std::function<void()> callback)
            : clock(&clock), interval(interval), callback(std::move(callback)) {}
        ~ManualTimer() override {
            if (clock) {
                auto& list = clock->timers;
                list.erase(std::remove(list.begin(), list.end(), this), list.end());
            }
        }
        void start() override { due = clock ? clock->current + interval : 0; }
        void stop() override { due.reset(); }
        bool isActive() const override { return due.has_value(); }

        ManualClock* clock;
        TimeMs interval;
        std::function<void()> callback;
        std::optional<TimeMs> due;  // 下一次觸發的時間；沒在跑時為空
    };

    ManualTimer* nextDue(TimeMs target) const {
        ManualTimer* best = nullptr;
        for (ManualTimer* t : timers) {
            if (t->due && *t->due <= target && (!best || *t->due < *best->due)) {
                best = t;
            }
        }
        return best;
    }

    TimeMs current = 0;
    std::vector<ManualTimer*> timers;
};
