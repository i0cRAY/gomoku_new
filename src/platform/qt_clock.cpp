#include "platform/qt_clock.h"

#include <QTimer>

#include <utility>

namespace {

class QtTimer : public Timer {
public:
    QtTimer(TimeMs interval, std::function<void()> callback) : callback(std::move(callback)) {
        timer.setInterval(static_cast<int>(interval));
        QObject::connect(&timer, &QTimer::timeout, [this] { this->callback(); });
    }

    void start() override { timer.start(); }
    void stop() override { timer.stop(); }
    bool isActive() const override { return timer.isActive(); }

private:
    QTimer timer;
    std::function<void()> callback;
};

}  // namespace

QtClock::QtClock() {
    elapsed.start();
}

TimeMs QtClock::now() const {
    return elapsed.elapsed();
}

std::unique_ptr<Timer> QtClock::createTimer(TimeMs interval, std::function<void()> callback) {
    return std::make_unique<QtTimer>(interval, std::move(callback));
}
