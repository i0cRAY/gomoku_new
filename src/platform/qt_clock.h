#pragma once

#include <QElapsedTimer>

#include "core/clock.h"

// Clock 的 Qt 實作（design §4.7）：now() 用 QElapsedTimer，Timer 包一個 QTimer。
// 需要 Qt 的 event loop；整個程式共用一個，由 MainWindow 擁有
class QtClock : public Clock {
public:
    QtClock();

    TimeMs now() const override;
    std::unique_ptr<Timer> createTimer(TimeMs interval, std::function<void()> callback) override;

private:
    QElapsedTimer elapsed;
};
