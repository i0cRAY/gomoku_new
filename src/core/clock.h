#pragma once

#include <functional>
#include <memory>

#include "core/types.h"

// 時間來源（design §4.7、§2.2 R3）。純 C++：Session 只依賴它，正式程式用 QtClock（src/platform），
// 測試用 ManualClock。放在 core 是因為使用它的 src/app 與實作它的 src/platform 都只能依賴 core

// 定時呼叫一個 callback；物件被刪除時自動停止
class Timer {
public:
    virtual ~Timer() = default;
    virtual void start() = 0;  // 從現在起每 interval 呼叫一次 callback；已在跑時重新起算
    virtual void stop() = 0;
    virtual bool isActive() const = 0;
};

class Clock {
public:
    virtual ~Clock() = default;
    virtual TimeMs now() const = 0;  // 單調遞增的毫秒數，起點不重要，只拿來算差值
    virtual std::unique_ptr<Timer> createTimer(TimeMs interval, std::function<void()> callback) = 0;
};
